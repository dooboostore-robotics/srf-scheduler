#include "core/scheduler_model.hpp"

#include <stdexcept>
#include <utility>

#include "srf_engine/qos.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/core/bus.hpp"
#include "srf_viz/core/store.hpp"

namespace srf_scheduler::viz {

using srf_viz::core::Task;
using srf_viz::core::Unit;
namespace msgs = srf_engine::msgs;

namespace {
// scheduler/<method> 를 보는 로봇에게 (작업 스레드에서 부른다). 답 JSON
srf_engine::Json ask(srf_engine::Context& context, const std::string& method, const srf_engine::Json& params, const srf_engine::net::AppFilter& to) {
  const auto response = context.services().call<msgs::String, msgs::String>("scheduler/" + method, msgs::String{params.dump()}, to);
  return srf_engine::Json::parse(response.data).value_or(srf_engine::Json::object());
}

srf_engine::Json named(std::string name) {
  srf_engine::Json params = srf_engine::Json::object();
  params["name"] = std::move(name);
  return params;
}
}  // namespace

SchedulerModel::SchedulerModel(srf_viz::core::Bus& bus, srf_viz::core::Store& store)
    : bus_(bus), topic_(store.topic<msgs::String>("scheduler/status", srf_engine::QOS_LATCHED)) {}

std::optional<StatusView> SchedulerModel::status() const {
  const auto message = topic_.latest();
  if (polled_ && polled_->robot == bus_.robots().focus() && polled_->topic == message) return polled_->status;
  return message ? parse_status(message->data) : std::nullopt;
}

void SchedulerModel::tick(Clock::time_point now) {
  if (polling_ || now - polled_at_ < kPollEvery) return;
  polling_ = true;
  polled_at_ = now;
  const std::string robot = bus_.robots().focus();
  bus_.run([&context = bus_.node().context(), to = bus_.robots().target()]() -> std::optional<StatusView> {
        auto status = ask(context, "list", srf_engine::Json::object(), to);
        if (!status["ok"].as_bool()) return std::nullopt;
        srf_engine::Json params = srf_engine::Json::object();
        params["limit"] = 20;
        auto history = ask(context, "history", params, to);
        status["history"] = history["ok"].as_bool() ? history["runs"] : srf_engine::Json::array();
        return parse_status(status.dump());
      })
      .then(lifetime_.guard(), [this, robot](const srf_viz::core::Result<std::optional<StatusView>>& result) {
        polling_ = false;
        if (result && result.value()) polled_ = Polled{robot, topic_.latest(), *result.value()};
        // 실패 (노드 없음) 는 조용히 — 토픽 값을 그대로 보인다
      });
}

Task<Unit> SchedulerModel::call(std::string method, srf_engine::Json params) {
  return bus_.run([&context = bus_.node().context(), method = std::move(method), params = std::move(params), to = bus_.robots().target()] {
    const auto reply = ask(context, method, params, to);
    if (!reply["ok"].as_bool()) throw std::runtime_error(reply["error"].is_string() ? reply["error"].as_string() : std::string(srf_viz::tr("srf-scheduler.common.failed")));
  });
}

Task<Unit> SchedulerModel::add(std::string name, std::string cron, std::string goal) {
  auto params = named(std::move(name));
  params["cron"] = std::move(cron);
  params["goal"] = std::move(goal);
  return call("add", std::move(params));
}
Task<Unit> SchedulerModel::run(std::string name) { return call("run", named(std::move(name))); }
Task<Unit> SchedulerModel::cancel(std::string name) { return call("cancel", named(std::move(name))); }
Task<Unit> SchedulerModel::remove(std::string name) { return call("remove", named(std::move(name))); }
Task<Unit> SchedulerModel::set_enabled(std::string name, bool enabled) {
  auto params = named(std::move(name));
  params["enabled"] = enabled;
  return call("update", std::move(params));
}

}  // namespace srf_scheduler::viz
