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
#include "srf_viz/core/i18n.hpp"
#include "srf_viz/qt/background.hpp"
#include "srf_viz/qt/viz_model.hpp"
#include "srf_viz/qt/viz_window.hpp"
#include "srf_viz/qt/translator.hpp"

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

SchedulerPlugin::SchedulerPlugin() : VizPlugin({"scheduler", "srf-scheduler.common.schedule", "1.0", {}}) {}
SchedulerPlugin::~SchedulerPlugin() { shutdown(); }

void SchedulerPlugin::initialize(VizHost& host) {
  host.add_lang(SRF_SCHEDULER_LANG);
  if (active_) return;
  host_ = &host;
  dock_ = new QDockWidget(srf_viz::i18n::english("srf-scheduler.common.schedule"), &host.window());
  dock_->setObjectName("schedulerDock");
  dock_->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea | Qt::BottomDockWidgetArea);
  dock_->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable | QDockWidget::DockWidgetClosable);
  auto* panel = new QWidget(dock_);
  auto* layout = new QVBoxLayout(panel);
  layout->setContentsMargins(8, 8, 8, 8);

  now_ = srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.now");
  reply_ = srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.reply");
  layout->addWidget(now_);
  layout->addWidget(reply_);

  // ---- 추가 ----
  name_ = new QLineEdit(panel);
  srf_viz::qt::say(name_, "srf-scheduler.scheduler.name_e_g_morning_sort", "placeholderText");
  cron_ = new QLineEdit(panel);
  srf_viz::qt::say(cron_, "srf-scheduler.scheduler.cron_e_g_0_9", "placeholderText");
  goal_ = new QLineEdit(panel);
  srf_viz::qt::say(goal_, "srf-scheduler.scheduler.task_a_sentence_for_the", "placeholderText");
  add_ = srf_viz::qt::say(new QPushButton(panel), "srf-scheduler.scheduler.add");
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
  auto* hint = srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.cron_minute_hour_day_month");
  hint->setEnabled(false);  // 흐리게
  hint->setWordWrap(true);
  layout->addWidget(hint);

  // ---- 작업 ----
  layout->addWidget(srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.jobs"));
  jobs_ = new QTableWidget(0, 6, panel);
  srf_viz::qt::on_language(jobs_, [this] { jobs_->setHorizontalHeaderLabels({QObject::tr("srf-scheduler.scheduler.name"), "cron", QObject::tr("srf-scheduler.scheduler.next_run"), QObject::tr("srf-scheduler.scheduler.last"), QObject::tr("srf-scheduler.scheduler.state"), QObject::tr("srf-scheduler.scheduler.task")}); });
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
    auto* b = srf_viz::qt::say(new QPushButton(buttons), label);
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
  button(srf_viz::i18n::tr_later("srf-scheduler.scheduler.run_now"), [this, job_params] { if (!selected_job().isEmpty()) call("run", job_params(false)); });
  button(srf_viz::i18n::tr_later("srf-scheduler.scheduler.cancel"), [this, job_params] { if (!selected_job().isEmpty()) call("cancel", job_params(false)); });
  toggle_ = button(srf_viz::i18n::tr_later("srf-scheduler.scheduler.turn_off"), [this, job_params] { if (!selected_job().isEmpty()) call("update", job_params(true)); });
  connect(jobs_, &QTableWidget::itemSelectionChanged, this, &SchedulerPlugin::update_toggle);
  button(srf_viz::i18n::tr_later("srf-scheduler.scheduler.delete"), [this, job_params] {
    const QString name = selected_job();
    if (!name.isEmpty() && QMessageBox::question(dock_, QObject::tr("srf-scheduler.scheduler.delete"), QObject::tr("srf-scheduler.scheduler.delete_2").arg(name)) == QMessageBox::Yes) call("remove", job_params(false));
  });
  layout->addWidget(buttons);

  layout->addWidget(srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.running_now"));
  running_ = log_box(panel);
  layout->addWidget(running_);
  layout->addWidget(srf_viz::qt::say(new QLabel(panel), "srf-scheduler.scheduler.history_latest_first"));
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

bool SchedulerPlugin::selected_enabled() const {
  const int row = jobs_->currentRow();
  return row < 0 || jobs_->item(row, 4)->data(Qt::UserRole).toBool();
}

void SchedulerPlugin::update_toggle() { srf_viz::qt::say(toggle_, selected_enabled() ? srf_viz::i18n::tr_later("srf-scheduler.scheduler.turn_off") : srf_viz::i18n::tr_later("srf-scheduler.scheduler.turn_on")); }

QString SchedulerPlugin::selected_job() const {
  const int row = jobs_->currentRow();
  return row < 0 ? QString() : jobs_->item(row, 0)->text();
}

void SchedulerPlugin::call(const std::string& method, const std::string& json_params, bool clear_form) {
  auto params = srf_engine::Json::parse(json_params).value_or(srf_engine::Json::object());
  auto& context = host_->model().node().context();
  actions_->setEnabled(false);
  add_->setEnabled(false);
  reply_->setText(QObject::tr("srf-scheduler.scheduler.reply_2").arg(q(method)));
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
        reply_->setText(QObject::tr("srf-scheduler.scheduler.reply_3").arg(q(result ? result->first : error)));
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
  now_->setText(QObject::tr("srf-scheduler.scheduler.now_2").arg(q(status->now)));
  const QString keep = selected_job();
  jobs_->setRowCount(static_cast<int>(status->jobs.size()));
  int row = 0;
  for (const auto& job : status->jobs) {
    const QString state = job.running ? QObject::tr("srf-scheduler.scheduler.running") : job.enabled ? QString() : QObject::tr("srf-scheduler.scheduler.off");
    const std::string last = job.last_run + " " + job.last_state;
    const QString cells[] = {q(job.name), q(job.cron), q(job.next_run), q(last), state, q(job.action + ": " + job.goal)};
    for (int col = 0; col < 6; ++col) jobs_->setItem(row, col, new QTableWidgetItem(cells[col]));
    jobs_->item(row, 4)->setData(Qt::UserRole, job.enabled);
    if (q(job.name) == keep) jobs_->selectRow(row);
    ++row;
  }
  update_toggle();
  QStringList lines;
  for (const auto& run : status->running) lines << q(run_line(run));
  running_->setPlainText(lines.isEmpty() ? QObject::tr("srf-scheduler.scheduler.none") : lines.join('\n'));
  // 기록은 회차 상태 색으로 (web 의 STATE_LEVEL 과 같다: done 초록, running · cancelled 노랑, failed · timeout 빨강)
  history_->clear();
  if (status->history.empty()) history_->setPlainText(QObject::tr("srf-scheduler.scheduler.none"));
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
