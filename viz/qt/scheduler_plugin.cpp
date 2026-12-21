#include "scheduler_plugin.hpp"

#include <QDockWidget>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTimer>
#include <QVBoxLayout>
#include <QWidget>

#include <algorithm>

#include "core/scheduler_view.hpp"
#include "srf_engine/qos.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_window.hpp"

namespace srf_scheduler::viz {

using namespace srf_viz::qt;

namespace {

QString q(const std::string& text) { return QString::fromStdString(text); }

QPlainTextEdit* log_box(QWidget* parent) {
  auto* box = new QPlainTextEdit(parent);
  box->setReadOnly(true);
  box->setLineWrapMode(QPlainTextEdit::NoWrap);
  box->setMaximumHeight(110);
  return box;
}

}  // namespace

SchedulerPlugin::SchedulerPlugin() : VizPlugin({"scheduler", "Scheduler", "1.0", {}}) {}
SchedulerPlugin::~SchedulerPlugin() { shutdown(); }

void SchedulerPlugin::initialize(VizHost& host) {
  if (active_) return;
  host_ = &host;
  dock_ = new QDockWidget("스케줄", &host.window());
  dock_->setObjectName("schedulerDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(8, 8, 8, 8);

  now_ = new QLabel("지금: -", panel);
  reply_ = new QLabel("응답: -", panel);
  layout->addWidget(now_);
  layout->addWidget(reply_);

  // ---- 추가 ----
  name_ = new QLineEdit(panel);
  name_->setPlaceholderText("이름 (예: morning_sort)");
  cron_ = new QLineEdit(panel);
  cron_->setPlaceholderText("cron (예: 0 9 * * 1-5, @daily, @at 2026-12-01 09:00)");
  goal_ = new QLineEdit(panel);
  goal_->setPlaceholderText("할 일 (coordinator 에 보낼 문장, 예: 전부 분리수거해)");
  add_ = new QPushButton("추가", panel);
  layout->addWidget(name_);
  layout->addWidget(cron_);
  layout->addWidget(goal_);
  layout->addWidget(add_);
  connect(add_, &QPushButton::clicked, this, [this] {
    srf_engine::Json params = srf_engine::Json::object();
    params["name"] = name_->text().trimmed().toStdString();
    params["cron"] = cron_->text().trimmed().toStdString();
    params["goal"] = goal_->text().trimmed().toStdString();
    call("add", params.dump(), true);
  });
  auto* hint = new QLabel("cron = 분 시 일 월 요일 (요일 0·7=일). 말로도 된다: AI 패널에 \"매일 아침 9시에 분리수거해\"", panel);
  hint->setEnabled(false);  // 흐리게
  hint->setWordWrap(true);
  layout->addWidget(hint);

  // ---- 작업 ----
  layout->addWidget(new QLabel("작업", panel));
  jobs_ = new QTableWidget(0, 6, panel);
  jobs_->setHorizontalHeaderLabels({"이름", "cron", "다음 실행", "마지막", "상태", "할 일"});
  jobs_->setSelectionBehavior(QAbstractItemView::SelectRows);
  jobs_->setSelectionMode(QAbstractItemView::SingleSelection);
  jobs_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  jobs_->verticalHeader()->setVisible(false);
  jobs_->horizontalHeader()->setStretchLastSection(true);
  layout->addWidget(jobs_, 1);
  auto* buttons = actions_ = new QWidget(panel);
  auto* row = new QHBoxLayout(buttons);
  row->setContentsMargins(0, 0, 0, 0);
  const auto button = [&](const char* label, auto&& action) {
    auto* b = new QPushButton(label, buttons);
    row->addWidget(b);
    connect(b, &QPushButton::clicked, this, action);
    return b;
  };
  const auto job_params = [this](bool toggle) {
    srf_engine::Json params = srf_engine::Json::object();
    params["name"] = selected_job().toStdString();
    if (toggle) params["enabled"] = !selected_enabled();  // 켜진 작업이면 끄고, 꺼진 작업이면 켠다
    return params.dump();
  };
  button("지금 실행", [this, job_params] { if (!selected_job().isEmpty()) call("run", job_params(false)); });
  button("취소", [this, job_params] { if (!selected_job().isEmpty()) call("cancel", job_params(false)); });
  toggle_ = button("끄기", [this, job_params] { if (!selected_job().isEmpty()) call("update", job_params(true)); });
  connect(jobs_, &QTableWidget::itemSelectionChanged, this, &SchedulerPlugin::update_toggle);
  button("삭제", [this, job_params] {
    const QString name = selected_job();
    if (!name.isEmpty() && QMessageBox::question(dock_, "삭제", name + " 삭제?") == QMessageBox::Yes) call("remove", job_params(false));
  });
  layout->addWidget(buttons);

  layout->addWidget(new QLabel("돌고 있는 회차", panel));
  running_ = log_box(panel);
  layout->addWidget(running_);
  layout->addWidget(new QLabel("회차 기록 (최근 것부터)", panel));
  history_ = log_box(panel);
  layout->addWidget(history_);

  dock_->setWidget(panel);
  host.add_dock(dock_, Qt::RightDockWidgetArea);

  host.model().node().subscribe<srf_engine::msgs::String>(
      "scheduler/status",
      [this](const srf_engine::msgs::String& message) {
        std::lock_guard<std::mutex> lock(mutex_);
        status_ = message.data;
        changed_ = true;
      },
      srf_engine::QOS_LATCHED);

  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &SchedulerPlugin::refresh);
  timer_->start(500);
  poll_ = new QTimer(this);
  connect(poll_, &QTimer::timeout, this, [this] {
    if (polling_) return;
    polling_ = true;
    auto& context = host_->model().node().context();
    run_in_background(this, [&context] { return fetch_status(context); },
                      [this](std::optional<std::optional<StatusView>> status, const std::string&) {
                        polling_ = false;
                        if (active_ && status && *status) show(**status);  // 노드가 없으면 (오류) 조용히 넘긴다
                      });
  });
  poll_->start(15000);
  active_ = true;
}

void SchedulerPlugin::shutdown() {
  if (!active_) return;
  active_ = false;
  if (timer_ != nullptr) timer_->stop();
  if (poll_ != nullptr) poll_->stop();
  if (dock_ != nullptr) {
    dock_->deleteLater();
    dock_ = nullptr;
  }
}

// 5번째 칸 "상태" 에 (꺼짐) 이 있으면 꺼진 작업
bool SchedulerPlugin::selected_enabled() const {
  const int row = jobs_->currentRow();
  return row < 0 || !jobs_->item(row, 4)->text().contains("꺼짐");
}

void SchedulerPlugin::update_toggle() { toggle_->setText(selected_enabled() ? "끄기" : "켜기"); }

QString SchedulerPlugin::selected_job() const {
  const int row = jobs_->currentRow();
  return row < 0 ? QString() : jobs_->item(row, 0)->text();
}

void SchedulerPlugin::call(const std::string& method, const std::string& json_params, bool clear_form) {
  auto params = srf_engine::Json::parse(json_params).value_or(srf_engine::Json::object());
  auto& context = host_->model().node().context();
  actions_->setEnabled(false);
  add_->setEnabled(false);
  reply_->setText("응답: " + q(method) + " 처리 중…");
  run_in_background(
      this,
      [&context, method, params = std::move(params)] {
        bool ok = false;
        std::string text = srf_scheduler::viz::call(context, method, params, &ok);
        return std::make_pair(text, ok);
      },
      [this, clear_form](std::optional<std::pair<std::string, bool>> result, const std::string& error) {
        if (!active_) return;  // 닫힌 뒤면 위젯이 없다
        actions_->setEnabled(true);
        add_->setEnabled(true);
        reply_->setText("응답: " + q(result ? result->first : error));
        if (result && result->second && clear_form) {
          name_->clear();
          goal_->clear();
        }
      });
}

void SchedulerPlugin::refresh() {
  std::string text;
  {
    std::lock_guard<std::mutex> lock(mutex_);
    if (!changed_) return;
    changed_ = false;
    text = status_;
  }
  const auto status = parse_status(text);
  if (status) show(*status);  // 깨진 메시지는 건너뛴다
}

void SchedulerPlugin::show(const StatusView& view) {
  const StatusView* status = &view;
  now_->setText("지금: " + q(status->now));
  const QString keep = selected_job();
  jobs_->setRowCount(static_cast<int>(status->jobs.size()));
  int row = 0;
  for (const auto& job : status->jobs) {
    const std::string state = job.running ? "● 실행 중" : job.enabled ? "" : "(꺼짐)";
    const std::string last = job.last_run + " " + job.last_state;
    const QString cells[] = {q(job.name), q(job.cron), q(job.next_run), q(last), q(state), q(job.action + ": " + job.goal)};
    for (int col = 0; col < 6; ++col) jobs_->setItem(row, col, new QTableWidgetItem(cells[col]));
    if (q(job.name) == keep) jobs_->selectRow(row);
    ++row;
  }
  update_toggle();
  QStringList lines;
  for (const auto& run : status->running) lines << q(run_line(run));
  running_->setPlainText(lines.isEmpty() ? "(없음)" : lines.join('\n'));
  // 기록은 회차 상태 색으로 (web 의 STATE_LEVEL 과 같다: done 초록, running · cancelled 노랑, failed · timeout 빨강)
  history_->clear();
  if (status->history.empty()) history_->setPlainText("(없음)");
  for (std::size_t i = 0; i < std::min<std::size_t>(20, status->history.size()); ++i) {
    const std::string& state = status->history[i].state;
    const char* color = state == "done"                          ? "#54d18c"
                        : state == "running" || state == "cancelled" ? "#ffb36b"
                        : state == "failed" || state == "timeout"    ? "#ff6b6b"
                                                                     : nullptr;
    const QString line = q(run_line(status->history[i])).toHtmlEscaped();
    history_->appendHtml(color ? QString("<span style='color:%1'>%2</span>").arg(color, line) : line);
  }
}

}  // namespace srf_scheduler::viz
