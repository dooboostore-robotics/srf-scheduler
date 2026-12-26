#include "tui/scheduler_page.hpp"

#include <algorithm>
#include <utility>

#include "core/scheduler_model.hpp"
#include "srf_viz/core/i18n.hpp"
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

SchedulerPage::SchedulerPage(tui::App& app, SchedulerModel& model) : Menu(srf_viz::i18n::tr_later("srf-scheduler.common.schedule"), Place::Main), app_(app), model_(model) { rebuild(); }

void SchedulerPage::tick() {
  model_.tick();
  if (signature(model_.status()) != shown_) rebuild();
}

void SchedulerPage::rebuild() {
  clear_items();
  const auto status = model_.status();
  shown_ = signature(status);
  add<tui::ActionItem>("a", srf_viz::i18n::tr_later("srf-scheduler.scheduler.add_a_job"), [this] { add_job(); });
  if (!status || status->jobs.empty()) add<tui::InfoItem>(srf_viz::i18n::tr_later("srf-scheduler.scheduler.no_jobs"));
  if (!status) return;
  for (std::size_t i = 0; i < status->jobs.size(); ++i) {
    const JobView job = status->jobs[i];
    const std::string label = job.name + "  " + (job.running ? srf_viz::tr("srf-scheduler.scheduler.running") : job.enabled ? "" : srf_viz::tr("srf-scheduler.scheduler.off"));
    add<tui::ActionItem>(i < 9 ? std::to_string(i + 1) : std::string(), label, [this, job] { open_job(job); });
  }
}

tui::Lines SchedulerPage::center_lines() {
  const auto status = model_.status();
  if (!status) return {{srf_viz::tr("srf-scheduler.scheduler.no_schedule_no_scheduler_node"), core::Tone::Dim}};
  tui::Lines lines;
  lines.push_back({srf_viz::i18n::text("srf-scheduler.scheduler.now_3", status->now.c_str()), core::Tone::Normal, true});
  lines.push_back({""});
  lines.push_back({srf_viz::tr("srf-scheduler.scheduler.jobs"), core::Tone::Dim});
  if (status->jobs.empty()) lines.push_back({std::string("  ") + srf_viz::tr("srf-scheduler.scheduler.none"), core::Tone::Dim});
  for (const auto& job : status->jobs) {
    lines.push_back({"  " + job.name + "  " + job.cron + " · " + srf_viz::i18n::text("srf-scheduler.scheduler.next_last", dash(job.next_run).c_str(), dash(job.last_run).c_str(), job.last_state.c_str()),
                     job.running ? core::Tone::Warn : job.enabled ? core::Tone::Normal : core::Tone::Dim});
    lines.push_back({"    → " + job.action + ": " + job.goal, core::Tone::Dim});
  }
  lines.push_back({""});
  lines.push_back({srf_viz::tr("srf-scheduler.scheduler.running_now"), core::Tone::Dim});
  if (status->running.empty()) lines.push_back({std::string("  ") + srf_viz::tr("srf-scheduler.scheduler.none"), core::Tone::Dim});
  for (const auto& run : status->running) lines.push_back({.text = "  " + run_line(run), .figure = core::Flow{}});
  lines.push_back({""});
  lines.push_back({srf_viz::tr("srf-scheduler.scheduler.history_latest_first"), core::Tone::Dim});
  if (status->history.empty()) lines.push_back({std::string("  ") + srf_viz::tr("srf-scheduler.scheduler.none"), core::Tone::Dim});
  for (std::size_t i = 0; i < std::min<std::size_t>(12, status->history.size()); ++i) {
    lines.push_back({"  " + run_line(status->history[i]), state_tone(status->history[i].state)});
  }
  return lines;
}

void SchedulerPage::open_job(const JobView& job) {
  const std::string name = job.name;
  const bool enabled = job.enabled;
  app_.ui().select(name, {srf_viz::tr("srf-scheduler.scheduler.run_now"), srf_viz::tr("srf-scheduler.scheduler.cancel"), enabled ? srf_viz::tr("srf-scheduler.scheduler.turn_off") : srf_viz::tr("srf-scheduler.scheduler.turn_on"), srf_viz::tr("srf-scheduler.scheduler.delete")}, [this, name, enabled](std::optional<std::size_t> picked) {
    if (!picked) return;
    switch (*picked) {
      case 0: done(srf_viz::tr("srf-scheduler.scheduler.run_now"), model_.run(name), srf_viz::i18n::text("srf-scheduler.scheduler.running_now_2", name.c_str())); return;
      case 1: done(srf_viz::tr("srf-scheduler.scheduler.cancel"), model_.cancel(name), srf_viz::i18n::text("srf-scheduler.scheduler.cancelled", name.c_str())); return;
      case 2: done(enabled ? srf_viz::tr("srf-scheduler.scheduler.turn_off") : srf_viz::tr("srf-scheduler.scheduler.turn_on"), model_.set_enabled(name, !enabled), enabled ? srf_viz::i18n::text("srf-scheduler.scheduler.turned_off", name.c_str()) : srf_viz::i18n::text("srf-scheduler.scheduler.turned_on", name.c_str())); return;
      default: break;
    }
    core::ConfirmSpec spec;
    spec.title = srf_viz::tr("srf-scheduler.scheduler.delete_the_job");
    spec.body = {srf_viz::i18n::text("srf-scheduler.scheduler.deletes_it_from_the_schedule", name.c_str())};
    spec.question = srf_viz::tr("srf-scheduler.scheduler.delete_it");
    spec.danger = true;
    app_.ui().confirm(spec, [this, name](bool yes) {
      if (yes) done(srf_viz::tr("srf-scheduler.scheduler.delete"), model_.remove(name), srf_viz::i18n::text("srf-scheduler.scheduler.deleted", name.c_str()));
    });
  });
}

void SchedulerPage::add_job() {
  core::FormSpec spec;
  spec.title = srf_viz::tr("srf-scheduler.scheduler.add_a_job");
  spec.body = {srf_viz::tr("srf-scheduler.scheduler.cron_minute_hour_day_month")};
  const auto required = [](std::string key, std::string label, std::string hint) {
    core::FormField field;
    field.validate = core::not_empty(label);
    field.key = std::move(key);
    field.label = std::move(label);
    field.hint = std::move(hint);
    return field;
  };
  spec.fields = {required("name", srf_viz::tr("srf-scheduler.scheduler.name"), srf_viz::tr("srf-scheduler.scheduler.e_g_morning_sort")), required("cron", "cron", srf_viz::tr("srf-scheduler.scheduler.e_g_0_9_1")),
                 required("goal", srf_viz::tr("srf-scheduler.scheduler.task"), srf_viz::tr("srf-scheduler.scheduler.a_sentence_for_the_coordinator"))};
  spec.submit = srf_viz::tr("srf-scheduler.scheduler.add");
  app_.ui().form(spec, [this](std::optional<core::FormValues> values) {
    if (!values) return;
    const std::string name = (*values)["name"];
    done(srf_viz::tr("srf-scheduler.scheduler.add"), model_.add(name, (*values)["cron"], (*values)["goal"]), srf_viz::i18n::text("srf-scheduler.scheduler.added", name.c_str()));
  });
}

void SchedulerPage::done(const std::string& label, core::Task<core::Unit> task, std::string ok_text) {
  app_.ui().run(label, task, lifetime_.guard(), [this, ok_text = std::move(ok_text)](const core::Unit&) { app_.ui().toast(ok_text); });
}

}  // namespace srf_scheduler::viz
