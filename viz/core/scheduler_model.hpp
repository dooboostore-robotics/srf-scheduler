#pragma once
// 스케줄 모델: 보는 로봇의 scheduler/status (작업 · 돌고 있는 회차 · 기록) 와 scheduler/<method> 서비스 (add · update · remove · run · cancel).
// 토픽은 바뀔 때만 와서 다음 실행 · 경과 초가 멈춰 보이므로, 15 초마다 list + history 로 새로 한다 (web 과 같다). 서비스의 답은 Task 로 온다.
#include <chrono>
#include <memory>
#include <optional>
#include <string>

#include "scheduler_view.hpp"
#include "srf_engine/msgs.hpp"
#include "srf_viz/core/lifetime.hpp"
#include "srf_viz/core/task.hpp"
#include "srf_viz/core/topic_slot.hpp"

namespace srf_viz::core {
class ActionService;
class ServiceService;
class TopicService;
class Worker;
}  // namespace srf_viz::core

namespace srf_scheduler::viz {

class SchedulerModel {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr std::chrono::seconds kPollEvery{15};

  SchedulerModel(srf_viz::core::TopicService& topics, srf_viz::core::ServiceService& services, srf_viz::core::ActionService& actions, srf_viz::core::Worker& worker);

  // 보는 로봇의 최신 상태 (토픽과 새로 고침 중 새것). 없으면 nullopt
  [[nodiscard]] std::optional<StatusView> status() const;
  // 화면 스레드에서 자주: kPollEvery 마다 새로 고침을 건다
  void tick(Clock::time_point now = Clock::now());

  // 실패 (ok:false · 서비스 없음) 는 Task 의 오류로
  srf_viz::core::Task<srf_viz::core::Unit> add(std::string name, std::string cron, std::string goal);
  srf_viz::core::Task<srf_viz::core::Unit> run(std::string name);
  srf_viz::core::Task<srf_viz::core::Unit> cancel(std::string name);
  srf_viz::core::Task<srf_viz::core::Unit> set_enabled(std::string name, bool enabled);
  srf_viz::core::Task<srf_viz::core::Unit> remove(std::string name);

 private:
  struct Polled {
    std::string robot;                                      // 물어본 로봇 (보는 로봇이 바뀌면 버린다)
    std::shared_ptr<const srf_engine::msgs::String> topic;  // 답이 왔을 때의 토픽 값 — 토픽이 그 뒤로 바뀌면 토픽이 새것
    StatusView status;
  };
  srf_viz::core::Task<srf_viz::core::Unit> call(const std::string& method, const srf_engine::Json& params);

  srf_viz::core::TopicService& topics_;
  srf_viz::core::ServiceService& services_;
  srf_viz::core::ActionService& actions_;
  srf_viz::core::Worker& worker_;
  srf_viz::core::TopicSlot<srf_engine::msgs::String>& topic_;
  std::optional<Polled> polled_;
  Clock::time_point polled_at_{};
  bool polling_ = false;
  srf_viz::core::Lifetime lifetime_;
};

}  // namespace srf_scheduler::viz
