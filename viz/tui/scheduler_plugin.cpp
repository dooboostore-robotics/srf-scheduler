#include "tui/scheduler_plugin.hpp"

#include <utility>

#include "core/scheduler_model.hpp"
#include "tui/scheduler_page.hpp"
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/app.hpp"
#include "srf_viz/tui/menus/go_menu.hpp"

namespace srf_scheduler::viz {

SchedulerTuiPlugin::SchedulerTuiPlugin(std::string menu_key) : menu_key_(std::move(menu_key)) {}
SchedulerTuiPlugin::~SchedulerTuiPlugin() = default;

void SchedulerTuiPlugin::install(srf_viz::tui::App& app) {
  app.add_lang(SRF_SCHEDULER_LANG);
  model_ = std::make_unique<SchedulerModel>(app.topics(), app.services(), app.actions(), app.worker());
  SchedulerModel& model = *model_;
  app.navigator().route("scheduler", [&app, &model](const srf_viz::core::Params&) { return std::make_unique<SchedulerPage>(app, model); });
  app.window().main_menu().add<srf_viz::tui::GoMenu>(menu_key_, srf_viz::i18n::tr_later("srf-scheduler.scheduler.schedule_cron_jobs"), app.window(), [&app] { return app.navigator().make("scheduler"); });
}

}  // namespace srf_scheduler::viz
