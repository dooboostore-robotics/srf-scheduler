#pragma once
// 스케줄 탭 (Menu): 가운데 큰 보기 = 지금 · 작업 · 돌고 있는 회차 · 회차 기록, 오른쪽 = 작업 추가 · 작업마다 한 줄.
// 작업 줄을 고르면 지금 실행 / 취소 / 켜기·끄기 / 삭제 를 묻는다 (삭제는 한 번 더 확인). 작업 목록이 바뀌면 메뉴를 다시 만든다.
#include <string>

#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/tui/menus/menu.hpp"

namespace srf_viz::tui {
class App;
}

namespace srf_scheduler::viz {

struct JobView;
class SchedulerModel;

class SchedulerPage final : public srf_viz::tui::Menu {
 public:
  SchedulerPage(srf_viz::tui::App& app, SchedulerModel& model);
  [[nodiscard]] srf_viz::tui::Lines center_lines() override;
  void tick() override;

 private:
  void rebuild();
  void open_job(const JobView& job);
  void add_job();
  void done(const std::string& label, srf_viz::core::Task<srf_viz::core::Unit> task, std::string ok_text);

  srf_viz::tui::App& app_;
  SchedulerModel& model_;
  std::string shown_;  // 메뉴를 만든 작업 목록 (이름 · 켜짐 · 실행 중)
  srf_viz::core::Lifetime lifetime_;
};

}  // namespace srf_scheduler::viz
