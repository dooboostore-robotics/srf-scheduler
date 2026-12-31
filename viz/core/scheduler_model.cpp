#include "core/scheduler_model.hpp"

#include <stdexcept>
#include <utility>

#include "srf_engine/qos.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/services/action_service.hpp"
#include "srf_viz/core/services/service_service.hpp"
#include "srf_viz/core/services/topic_service.hpp"
#include "srf_viz/core/worker.hpp"

namespace srf_scheduler::viz {

using srf_viz::core::Task;
using srf_viz::core::Unit;
namespace msgs = srf_engine::msgs;

namespace {
srf_engine::Json json(const msgs::String& answer) { return srf_engine::Json::parse(answer.data).value_or(srf_engine::Json::object()); }

srf_engine::Json named(std::string name) {
  srf_engine::Json params = srf_engine::Json::object();
  params["name"] = std::move(name);
  return params;
}

Unit check(const msgs::String& answer) {
  const auto reply = json(answer);
  if (!reply["ok"].as_bool()) throw std::runtime_error(reply["error"].is_string() ? srf_viz::i18n::received(reply["error"].as_string()) : std::string(srf_viz::tr("srf-scheduler.common.failed")));
  return Unit{};
}

// 작업 스레드에서 그 App 에 스케줄 이름 하나로 묻기
auto asking(srf_engine::Context& context, const char* service, std::string name) {
  return [&context, service, request = msgs::String{named(std::move(name)).dump()}](const srf_engine::net::AppFilter& to) {
    return check(context.services().call<msgs::String, msgs::String>(service, request, to));
  };
}
}  // namespace

SchedulerModel::SchedulerModel(srf_viz::core::TopicService& topics, srf_viz::core::ServiceService& services, srf_viz::core::ActionService& actions, srf_viz::core::Worker& worker)
    : topics_(topics), services_(services), actions_(actions), worker_(worker), topic_(topics.subscribe<msgs::String>("scheduler/status", srf_engine::QOS_LATCHED)) {}

std::optional<StatusView> SchedulerModel::status() const {
  const auto message = topic_.latest();
  if (polled_ && polled_->robot == topics_.robots().focus() && polled_->topic == message) return polled_->status;
  return message ? parse_status(message->data) : std::nullopt;
}

void SchedulerModel::tick(Clock::time_point now) {
  if (polling_ || now - polled_at_ < kPollEvery) return;
  polling_ = true;
  polled_at_ = now;
  const std::string robot = topics_.robots().focus();
  worker_.run(topics_.dispatcher(), [&context = topics_.node().context(), to = topics_.robots().target()]() -> std::optional<StatusView> {  // 둘을 이어서 묻는다
        const auto ask = [&](const char* service, const srf_engine::Json& params) { return json(context.services().call<msgs::String, msgs::String>(service, msgs::String{params.dump()}, to)); };
        auto status = ask("scheduler/list", srf_engine::Json::object());
        if (!status["ok"].as_bool()) return std::nullopt;
        srf_engine::Json params = srf_engine::Json::object();
        params["limit"] = 20;
        auto history = ask("scheduler/history", params);
        status["history"] = history["ok"].as_bool() ? history["runs"] : srf_engine::Json::array();
        return parse_status(status.dump());
      })
      .then(lifetime_.guard(), [this, robot](const srf_viz::core::Result<std::optional<StatusView>>& result) {
        polling_ = false;
        if (result && result.value()) polled_ = Polled{robot, topic_.latest(), *result.value()};
        // 실패 (노드 없음) 는 조용히 — 토픽 값을 그대로 보인다
      });
}

Task<Unit> SchedulerModel::call(const std::string& method, const srf_engine::Json& params) {
  return services_.call_service<msgs::String, msgs::String>("scheduler/" + method, msgs::String{params.dump()}, check);
}

Task<Unit> SchedulerModel::add(std::string name, std::string cron, std::string goal) {
  auto params = named(std::move(name));
  params["cron"] = std::move(cron);
  params["goal"] = std::move(goal);
  return call("add", params);
}
Task<Unit> SchedulerModel::run(std::string name) { return actions_.start_by(asking(topics_.node().context(), "scheduler/run", std::move(name))); }
Task<Unit> SchedulerModel::cancel(std::string name) { return actions_.stop_by({}, asking(topics_.node().context(), "scheduler/cancel", std::move(name))); }  // 이름 없음: 그 스케줄이 어느 액션을 돌리는지 모른다
Task<Unit> SchedulerModel::remove(std::string name) { return call("remove", named(std::move(name))); }
Task<Unit> SchedulerModel::set_enabled(std::string name, bool enabled) {
  auto params = named(std::move(name));
  params["enabled"] = enabled;
  return call("update", params);
}

}  // namespace srf_scheduler::viz
