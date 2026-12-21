#pragma once

#include <QObject>

#include <mutex>
#include <string>

#include "srf_viz/qt/viz_plugin.hpp"

class QDockWidget;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QTableWidget;
class QTimer;

namespace srf_scheduler::viz {

struct StatusView;

// 스케줄 패널 (web 의 scheduler.js 와 같은 기능): 작업 목록 · 돌고 있는 회차 · 회차 기록, 추가 · 지금 실행 · 취소 · 켜기/끄기 · 삭제.
// scheduler/status 토픽 (래치) 을 읽고 scheduler/<method> 서비스로 일한다.
class SchedulerPlugin final : public QObject, public srf_viz::qt::VizPlugin {
  Q_OBJECT

 public:
  SchedulerPlugin();
  ~SchedulerPlugin() override;

  void initialize(srf_viz::qt::VizHost& host) override;
  void shutdown() override;

 private:
  void refresh();
  void show(const StatusView& status);
  // scheduler/<method> 를 작업 스레드에서 부른다. 끝날 때까지 버튼을 막는다. clear_form: 성공하면 이름 · 할 일 칸을 비운다 (추가)
  void call(const std::string& method, const std::string& json_params, bool clear_form = false);
  [[nodiscard]] QString selected_job() const;
  [[nodiscard]] bool selected_enabled() const;
  void update_toggle();

  srf_viz::qt::VizHost* host_ = nullptr;
  QDockWidget* dock_ = nullptr;
  QTimer* timer_ = nullptr;
  QTimer* poll_ = nullptr;  // web 처럼 15 초마다 list + history (다음 실행 · 경과 초를 새로)
  QWidget* actions_ = nullptr;  // 작업 버튼 줄
  QPushButton* add_ = nullptr;
  QPushButton* toggle_ = nullptr;  // 켜기 · 끄기 (고른 작업에 따라 이름이 바뀐다, web 과 같다)
  QLabel* now_ = nullptr;
  QLabel* reply_ = nullptr;
  QLineEdit* name_ = nullptr;
  QLineEdit* cron_ = nullptr;
  QLineEdit* goal_ = nullptr;
  QTableWidget* jobs_ = nullptr;
  QPlainTextEdit* running_ = nullptr;
  QPlainTextEdit* history_ = nullptr;
  std::mutex mutex_;  // 구독 콜백 (다른 스레드) 과 화면이 같이 본다
  std::string status_;
  bool changed_ = false;
  bool active_ = false;
  bool polling_ = false;
};

}  // namespace srf_scheduler::viz
