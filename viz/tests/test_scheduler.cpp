// 스케줄 화면 시험: 상태 토픽 → 목록, 지금 실행 · 끄기 · 삭제 확인 · 추가 폼이 정말 scheduler/<method> 서비스로 나가는지,
// 15 초 새로 고침 (list + history) 이 토픽보다 새 값을 보이는지
#include <atomic>
#include <chrono>
#include <future>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include "core/scheduler_model.hpp"
#include "tui/scheduler_plugin.hpp"
#include "srf_engine/context.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_engine/node.hpp"
#include "srf_engine/util/json.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/testing/tui_driver.hpp"
#include "test_framework.hpp"

using namespace std::chrono_literals;
namespace msgs = srf_engine::msgs;

namespace {
template <class Pred>
bool until(srf_viz::tui::TuiDriver& drive, Pred pred) {
  for (int i = 0; i < 300; ++i) {
    drive.draw();
    if (pred()) return true;
    std::this_thread::sleep_for(10ms);
  }
  return false;
}

const char* kStatus = R"({"now":"2026-12-21 09:00","jobs":[{"name":"morning","cron":"0 9 * * *","action":"goal","goal":"sort the bins",
  "next_run":"2026-12-22 09:00","last_run":"","last_state":"","enabled":true,"running":false}],
  "running":[],"history":[{"run_id":7,"seconds":12,"job":"morning","trigger":"cron","started":"08:00","state":"done","result":"ok"}]})";
}  // namespace

SRF_TEST(scheduler_page_lists_jobs_and_calls_services) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  std::mutex mutex;
  std::vector<std::string> calls;  // "method name [extra]"
  std::vector<srf_engine::ServiceServer> services;
  for (const char* method : {"add", "update", "remove", "run", "cancel"}) {
    services.push_back(robot.create_service<msgs::String, msgs::String>(std::string("scheduler/") + method, [&, method](const msgs::String& r) {
      const auto p = srf_engine::Json::parse(r.data).value_or(srf_engine::Json::object());
      std::string line = std::string(method) + " " + p["name"].as_string();
      if (p["enabled"].is_bool()) line += p["enabled"].as_bool() ? " on" : " off";
      if (p["cron"].is_string()) line += " " + p["cron"].as_string() + " / " + p["goal"].as_string();
      std::lock_guard<std::mutex> lock(mutex);
      calls.push_back(line);
      return msgs::String{R"({"ok":true})"};
    }));
  }
  const auto called = [&](const std::string& line) {
    std::lock_guard<std::mutex> lock(mutex);
    for (const auto& c : calls) {
      if (c == line) return true;
    }
    return false;
  };

  srf_viz::tui::App app(context, {.title = "t"});
  app.install(std::make_unique<srf_scheduler::viz::SchedulerTuiPlugin>());
  srf_viz::tui::TuiDriver drive(app, 140, 40);

  drive.open_tab("j");
  CHECK(drive.shows("Main › Schedule"));
  CHECK(drive.shows("No schedule"));
  robot.publish("scheduler/status", msgs::String{kStatus}, srf_engine::QOS_LATCHED);
  CHECK(until(drive, [&] { return drive.shows("1) morning"); }));
  CHECK(drive.shows("morning  0 9 * * * · next 2026-12-22 09:00"));
  CHECK(drive.shows("→ goal: sort the bins"));
  CHECK(drive.shows("#7 08:00 morning [cron] done 12s ok"));

  drive.press("1").press("enter").press("enter");  // morning → 지금 실행
  CHECK(until(drive, [&] { return called("run morning") && drive.shows("Running now: morning"); }));

  drive.press("1").press("enter").press("down").press("down").press("enter");  // 끄기
  CHECK(until(drive, [&] { return called("update morning off") && drive.shows("Turned off: morning"); }));

  drive.press("1").press("enter").press("down").press("down").press("down").press("enter");  // 삭제 → 확인
  CHECK(drive.shows("Delete it?"));
  drive.press("n");
  std::this_thread::sleep_for(50ms);
  CHECK(called("remove morning") == false);
  drive.press("1").press("enter").press("down").press("down").press("down").press("enter").press("y");
  CHECK(until(drive, [&] { return called("remove morning") && drive.shows("Deleted: morning"); }));

  drive.press("a").press("enter");  // 작업 추가 폼: 빈 칸은 거절
  drive.press("enter");
  CHECK(drive.shows("Missing: Name"));
  drive.type("night").press("tab").type("@daily").press("tab").type("patrol").press("enter");
  CHECK(until(drive, [&] { return called("add night @daily / patrol") && drive.shows("Added: night"); }));
}

// 취소는 앞의 막힌 일을 기다리지 않고, 그 앞에 넣어 아직 안 나간 "지금 실행" 은 뒤에 나가지 않는다
SRF_TEST(scheduler_cancel_waits_for_nothing) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  std::atomic<int> runs{0}, cancels{0};
  auto run = robot.create_service<msgs::String, msgs::String>("scheduler/run", [&](const msgs::String&) { return ++runs, msgs::String{R"({"ok":true})"}; });
  auto cancel = robot.create_service<msgs::String, msgs::String>("scheduler/cancel", [&](const msgs::String&) { return ++cancels, msgs::String{R"({"ok":true})"}; });
  srf_viz::tui::App app(context, {.title = "t"});
  srf_scheduler::viz::SchedulerModel model(app.topics(), app.services(), app.actions(), app.worker());
  srf_viz::tui::TuiDriver drive(app, 80, 20);
  std::promise<void> release;
  const auto held = release.get_future().share();
  for (int i = 0; i < 2; ++i) (void)app.worker().run(app.store().dispatcher(), [held] { held.wait(); });
  srf_viz::core::Lifetime owner;
  std::string answer;
  model.run("morning").then(owner.guard(), [&](const srf_viz::core::Result<srf_viz::core::Unit>& r) { answer = r ? "ok" : "refused"; });
  (void)model.cancel("morning");
  CHECK(until(drive, [&] { return cancels == 1; }));
  release.set_value();
  CHECK(until(drive, [&] { return !answer.empty(); }));
  CHECK(answer == "refused" && runs == 0);
}

SRF_TEST(scheduler_model_poll_overrides_stale_topic) {
  srf_engine::Context context;
  srf_engine::Node robot(context, "robot", {{"node_diagnostics_period", 0.0}});
  auto list = robot.create_service<msgs::String, msgs::String>("scheduler/list", [](const msgs::String&) {
    return msgs::String{R"({"ok":true,"now":"polled-now","jobs":[],"running":[]})"};
  });
  auto history = robot.create_service<msgs::String, msgs::String>("scheduler/history", [](const msgs::String&) {
    return msgs::String{R"({"ok":true,"runs":[]})"};
  });
  srf_viz::tui::App app(context, {.title = "t"});
  srf_scheduler::viz::SchedulerModel model(app.topics(), app.services(), app.actions(), app.worker());
  robot.publish("scheduler/status", msgs::String{kStatus}, srf_engine::QOS_LATCHED);
  srf_viz::tui::TuiDriver drive(app, 80, 20);
  CHECK(until(drive, [&] { return model.status() && model.status()->now == "2026-12-21 09:00"; }));
  model.tick();  // 처음 tick 은 바로 새로 고친다
  CHECK(until(drive, [&] { return model.status() && model.status()->now == "polled-now"; }));
}
