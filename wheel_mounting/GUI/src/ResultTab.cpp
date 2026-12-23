#include "GUI/ResultTab.h"

#include <QAbstractTableModel>
#include <QColor>
#include <QHeaderView>
#include <QLabel>
#include <QTableView>
#include <QVBoxLayout>

#include "GUI/WorkflowRunner.h"

namespace wm {

namespace {
enum Column { kRun, kAppId, kSensorId, kResult, kX, kY, kZ, kYaw, kPitch, kRoll, kTime, kColumns };
}

/// Shows the runner's list directly, so long stress tests stay fast.
class ResultModel : public QAbstractTableModel {
 public:
  ResultModel(const WorkflowRunner& runner, QObject* parent)
      : QAbstractTableModel(parent), runner_(runner), rows_(static_cast<int>(runner.results().size())) {}

  int rowCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : rows_; }
  int columnCount(const QModelIndex& parent = {}) const override { return parent.isValid() ? 0 : kColumns; }

  QVariant headerData(int section, Qt::Orientation o, int role) const override {
    static const QString names[] = {"Run\nCounter", "App ID", "Sensor ID", "Result", "PoseDiff\nX [mm]", "PoseDiff\nY [mm]",
                                    "PoseDiff\nZ [mm]", QString::fromUtf8("PoseDiff\nYaw [°]"), QString::fromUtf8("PoseDiff\nPitch [°]"),
                                    QString::fromUtf8("PoseDiff\nRoll [°]"), "Total Cycle\nTime [ms]"};
    if (o != Qt::Horizontal || section < 0 || section >= kColumns) return {};
    if (role == Qt::DisplayRole) return names[section];
    if (role == Qt::ToolTipRole && section == kTime)
      return "From the first command of the run (Reset, if the PLC sends it) to the result, including the pauses of the PLC";
    return {};
  }

  QVariant data(const QModelIndex& index, int role) const override {
    if (!index.isValid()) return {};
    const std::size_t i = static_cast<std::size_t>(rows_ - 1 - index.row());   // newest on top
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
    beginInsertRows({}, 0, 0);
    ++rows_;
    endInsertRows();
  }

 private:
  const WorkflowRunner& runner_;
  int rows_;
};

ResultTab::ResultTab(WorkflowRunner& runner, QWidget* parent) : QWidget(parent) {
  model_ = new ResultModel(runner, this);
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

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(empty_);
  lay->addWidget(table_, 1);
  connect(&runner, &WorkflowRunner::runFinished, this, &ResultTab::onRunFinished);
}

void ResultTab::onRunFinished() {
  model_->addNewest();
  empty_->hide();
}

}  // namespace wm
