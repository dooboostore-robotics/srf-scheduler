#pragma once
// srf-scheduler 스케줄 기능 (터미널): 경로 "scheduler" 로 SchedulerPage, 메인 메뉴 한 줄.
#include <memory>
#include <string>

#include "srf_viz/core/i18n.hpp"
#include "srf_viz/tui/plugin.hpp"

namespace srf_scheduler::viz {

class SchedulerModel;

class SchedulerTuiPlugin final : public srf_viz::tui::Plugin {
 public:
  explicit SchedulerTuiPlugin(std::string menu_key = "j");
  ~SchedulerTuiPlugin() override;
  [[nodiscard]] srf_viz::tui::PluginInfo info() const override { return {"scheduler", srf_viz::tr("srf-scheduler.scheduler.schedule_cron_jobs")}; }
  void install(srf_viz::tui::App& app) override;

 private:
  std::string menu_key_;
  std::unique_ptr<SchedulerModel> model_;
};

}  // namespace srf_scheduler::viz
