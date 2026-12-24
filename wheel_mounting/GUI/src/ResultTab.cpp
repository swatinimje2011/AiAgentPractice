#include "GUI/ResultTab.h"

#include <QAbstractTableModel>
#include <QColor>
#include <QDateTime>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QSpinBox>
#include <QTableView>
#include <QVBoxLayout>
#include <algorithm>
#include <chrono>

#include "GUI/WorkflowRunner.h"

namespace wm {

namespace {
enum Column { kRun, kTimeOfDay, kAppId, kSensorId, kResult, kX, kY, kZ, kYaw, kPitch, kRoll, kTime, kColumns };

QDateTime finishedAt(const RunResult& r) {   // in local time
  return QDateTime::fromMSecsSinceEpoch(std::chrono::duration_cast<std::chrono::milliseconds>(r.finishedAt.time_since_epoch()).count());
}
}

/// Shows the newest entries of the runner's list directly, so long stress tests stay fast.
class ResultModel : public QAbstractTableModel {
 public:
  ResultModel(const WorkflowRunner& runner, QObject* parent)
      : QAbstractTableModel(parent), runner_(runner), runs_(static_cast<int>(runner.results().size())), rows_(std::min(runs_, limit_)) {}

  int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : rows_; }
  int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : kColumns; }

  QVariant headerData(int section, Qt::Orientation o, int role) const override {
    static const QString names[] = {"Run\nCounter", "Date and\nTime of Day", "App ID", "Sensor ID", "Result", "PoseDiff\nX [mm]", "PoseDiff\nY [mm]",
                                    "PoseDiff\nZ [mm]", QString::fromUtf8("PoseDiff\nYaw [°]"), QString::fromUtf8("PoseDiff\nPitch [°]"),
                                    QString::fromUtf8("PoseDiff\nRoll [°]"), "Total Cycle\nTime [ms]"};
    if (o != Qt::Horizontal || section < 0 || section >= kColumns) return {};
    if (role == Qt::DisplayRole) return names[section];
    if (role == Qt::ToolTipRole && section == kTimeOfDay) return "When the run ended";
    if (role == Qt::ToolTipRole && section == kTime)
      return "From the first command of the run (Reset, if the PLC sends it) to the result, including the pauses of the PLC";
    return {};
  }

  QVariant data(const QModelIndex& index, int role) const override {
    if (!index.isValid()) return {};
    const std::size_t i = static_cast<std::size_t>(runs_ - 1 - index.row());   // newest on top
    const RunResult& r = runner_.results()[i];
    if (role == Qt::TextAlignmentRole) return static_cast<int>(Qt::AlignCenter);
    if (role == Qt::ForegroundRole && index.column() == kResult) return r.ok() ? QColor(30, 132, 73) : QColor(192, 57, 43);
    if (role != Qt::DisplayRole) return {};
    const auto pose = [&r](double v, int decimals) {
      if (!r.ok()) return QString("-");
      const QString text = QString::number(v, 'f', decimals);
      return text.toDouble() == 0 ? QString::number(0.0, 'f', decimals) : text;   // no "-0.0"
    };
    switch (index.column()) {
      case kRun: return static_cast<qulonglong>(i + 1);
      case kTimeOfDay: return finishedAt(r).toString("yyyy-MM-dd  HH:mm:ss");
      case kAppId: return static_cast<int>(r.appId);
      case kSensorId: return static_cast<int>(r.sensorId);
      case kResult: {
        const auto code = static_cast<std::uint16_t>(r.error);
        return r.ok() ? QString("Passed") : QString("Failed (%1 %2)").arg(code).arg(errorName(code));
      }
      case kX: return pose(r.pose.xMm, 1);
      case kY: return pose(r.pose.yMm, 1);
      case kZ: return pose(r.pose.zMm, 1);
      case kYaw: return pose(r.pose.yawDeg, 2);
      case kPitch: return pose(r.pose.pitchDeg, 2);
      case kRoll: return pose(r.pose.rollDeg, 2);
      case kTime: return static_cast<qlonglong>(r.cycleMs);
      default: return {};
    }
  }

  void addNewest() {
    if (rows_ == limit_) resizeTo(rows_ - 1);   // the oldest one shown makes room
    beginInsertRows({}, 0, 0);
    ++runs_;
    ++rows_;
    endInsertRows();
  }

  /// Shows at most this many runs; hidden ones are kept and come back with a higher limit.
  void setLimit(int limit) {
    limit_ = limit;
    resizeTo(std::min(runs_, limit_));
  }

 private:
  void resizeTo(int rows) {   // adds or removes the oldest rows, at the bottom
    if (rows < rows_) {
      beginRemoveRows({}, rows, rows_ - 1);
      rows_ = rows;
      endRemoveRows();
    } else if (rows > rows_) {
      beginInsertRows({}, rows_, rows - 1);
      rows_ = rows;
      endInsertRows();
    }
  }

  const WorkflowRunner& runner_;
  int limit_ = ResultTab::kDefaultShown;
  int runs_;   // finished runs
  int rows_;   // of them shown
};

ResultTab::ResultTab(WorkflowRunner& runner, QWidget* parent) : QWidget(parent) {
  model_ = new ResultModel(runner, this);
  shown_ = new QSpinBox;
  shown_->setObjectName("resultLimit");
  shown_->setRange(1, kMaxShown);
  shown_->setValue(kDefaultShown);
  shown_->setKeyboardTracking(false);   // typing 250 does not show 2 and 25 results first
  shown_->setToolTip(QString("The newest runs are shown, 1 to %1").arg(kMaxShown));
  empty_ = new QLabel("No runs yet. Every run started by the PLC / robot adds one line.");
  empty_->setStyleSheet("color: #7f8c8d;");
  empty_->setVisible(model_->rowCount() == 0);
  table_ = new QTableView;
  table_->setObjectName("resultTable");
  table_->setModel(model_);
  table_->setAlternatingRowColors(true);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->verticalHeader()->hide();
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(kResult, QHeaderView::Interactive);
  table_->setColumnWidth(kResult, 260);   // room for the longest error name
  table_->horizontalHeader()->setSectionResizeMode(kTimeOfDay, QHeaderView::Interactive);
  table_->setColumnWidth(kTimeOfDay, table_->fontMetrics().horizontalAdvance("0000-00-00  00:00:00") + 20);
  table_->horizontalHeader()->setSectionResizeMode(kTime, QHeaderView::ResizeToContents);   // its title is not cut off in a small window

  auto* top = new QHBoxLayout;
  top->addWidget(new QLabel("Number of results to show:"));
  top->addWidget(shown_);
  top->addStretch(1);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  lay->addWidget(empty_);
  lay->addWidget(table_, 1);
  connect(&runner, &WorkflowRunner::runFinished, this, &ResultTab::onRunFinished);
  connect(shown_, &QSpinBox::valueChanged, this, [this](int n) { model_->setLimit(n); });
}

void ResultTab::onRunFinished() {
  model_->addNewest();
  empty_->hide();
}

}  // namespace wm
