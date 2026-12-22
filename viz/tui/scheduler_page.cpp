#include "tui/scheduler_page.hpp"

#include <algorithm>
#include <utility>

#include "core/scheduler_model.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/action_item.hpp"
#include "srf_viz/tui/menus/info_item.hpp"

namespace srf_scheduler::viz {

namespace core = srf_viz::core;
namespace tui = srf_viz::tui;

namespace {
std::string signature(const std::optional<StatusView>& status) {
  std::string out = status ? "+" : "-";
  if (status) {
    for (const auto& job : status->jobs) out += job.name + (job.enabled ? "1" : "0") + (job.running ? "r" : "") + "\n";
  }
  return out;
}

std::string dash(const std::string& s) { return s.empty() ? std::string("-") : s; }

core::Tone state_tone(const std::string& state) {
  if (state == "done") return core::Tone::Good;
  if (state == "failed" || state == "timeout") return core::Tone::Error;
  if (state == "running" || state == "cancelled") return core::Tone::Warn;
  return core::Tone::Dim;
}
}  // namespace

SchedulerPage::SchedulerPage(tui::App& app, SchedulerModel& model) : Menu("스케줄", Place::Main), app_(app), model_(model) { rebuild(); }

void SchedulerPage::tick() {
  model_.tick();
  if (signature(model_.status()) != shown_) rebuild();
}

void SchedulerPage::rebuild() {
  clear_items();
  const auto status = model_.status();
  shown_ = signature(status);
  add<tui::ActionItem>("a", "작업 추가", [this] { add_job(); });
  if (!status || status->jobs.empty()) add<tui::InfoItem>("작업 없음");
  if (!status) return;
  for (std::size_t i = 0; i < status->jobs.size(); ++i) {
    const JobView job = status->jobs[i];
    const std::string label = job.name + (job.running ? "  ● 실행 중" : job.enabled ? "" : "  (꺼짐)");
    add<tui::ActionItem>(i < 9 ? std::to_string(i + 1) : std::string(), label, [this, job] { open_job(job); });
  }
}

tui::Lines SchedulerPage::center_lines() {
  const auto status = model_.status();
  if (!status) return {{"스케줄 없음 (로봇에 scheduler 노드가 없거나 아직 안 왔다)", core::Tone::Dim}};
  tui::Lines lines;
  lines.push_back({"지금 " + status->now, core::Tone::Normal, true});
  lines.push_back({""});
  lines.push_back({"작업", core::Tone::Dim});
  if (status->jobs.empty()) lines.push_back({"  (없음)", core::Tone::Dim});
  for (const auto& job : status->jobs) {
    lines.push_back({"  " + job.name + "  " + job.cron + " · 다음 " + dash(job.next_run) + " · 마지막 " + dash(job.last_run) + " " + job.last_state,
                     job.running ? core::Tone::Warn : job.enabled ? core::Tone::Normal : core::Tone::Dim});
    lines.push_back({"    → " + job.action + ": " + job.goal, core::Tone::Dim});
  }
  lines.push_back({""});
  lines.push_back({"돌고 있는 회차", core::Tone::Dim});
  if (status->running.empty()) lines.push_back({"  (없음)", core::Tone::Dim});
  for (const auto& run : status->running) lines.push_back({.text = "  " + run_line(run), .figure = core::Flow{}});
  lines.push_back({""});
  lines.push_back({"회차 기록 (최근 것부터)", core::Tone::Dim});
  if (status->history.empty()) lines.push_back({"  (없음)", core::Tone::Dim});
  for (std::size_t i = 0; i < std::min<std::size_t>(12, status->history.size()); ++i) {
    lines.push_back({"  " + run_line(status->history[i]), state_tone(status->history[i].state)});
  }
  return lines;
}

void SchedulerPage::open_job(const JobView& job) {
  const std::string name = job.name;
  const bool enabled = job.enabled;
  app_.ui().select(name, {"지금 실행", "취소", enabled ? "끄기" : "켜기", "삭제"}, [this, name, enabled](std::optional<std::size_t> picked) {
    if (!picked) return;
    switch (*picked) {
      case 0: done("지금 실행", model_.run(name), "지금 실행: " + name); return;
      case 1: done("취소", model_.cancel(name), "취소했습니다: " + name); return;
      case 2: done(enabled ? "끄기" : "켜기", model_.set_enabled(name, !enabled), (enabled ? "껐습니다: " : "켰습니다: ") + name); return;
      default: break;
    }
    core::ConfirmSpec spec;
    spec.title = "작업 삭제";
    spec.body = {"로봇의 스케줄에서 \"" + name + "\" 을(를) 지웁니다. 되돌릴 수 없습니다."};
    spec.question = "지울까요?";
    spec.danger = true;
    app_.ui().confirm(spec, [this, name](bool yes) {
      if (yes) done("삭제", model_.remove(name), "지웠습니다: " + name);
    });
  });
}

void SchedulerPage::add_job() {
  core::FormSpec spec;
  spec.title = "작업 추가";
  spec.body = {"cron = 분 시 일 월 요일 (요일 0·7=일) · @daily 등. 말로도 된다: AI 패널에 \"매일 아침 9시에 분리수거해\""};
  const auto text = [](std::string key, std::string label, std::string hint) {
    core::FormField field;
    field.validate = core::not_empty(label);
    field.key = std::move(key);
    field.label = std::move(label);
    field.hint = std::move(hint);
    return field;
  };
  spec.fields = {text("name", "이름", "예: morning_sort"), text("cron", "cron", "예: 0 9 * * 1-5, @daily"),
                 text("goal", "할 일", "coordinator 에 보낼 문장")};
  spec.submit = "추가";
  app_.ui().form(spec, [this](std::optional<core::FormValues> values) {
    if (!values) return;
    const std::string name = (*values)["name"];
    done("추가", model_.add(name, (*values)["cron"], (*values)["goal"]), "추가했습니다: " + name);
  });
}

void SchedulerPage::done(const std::string& label, core::Task<core::Unit> task, std::string ok_text) {
  app_.ui().run(label, task, lifetime_.guard(), [this, ok_text = std::move(ok_text)](const core::Unit&) { app_.ui().toast(ok_text); });
}

}  // namespace srf_scheduler::viz
