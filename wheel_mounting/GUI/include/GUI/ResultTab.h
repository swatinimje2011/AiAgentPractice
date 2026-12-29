#pragma once
#include <QWidget>

class QLabel;
class QSpinBox;
class QTableView;

namespace wm {

class ResultModel;
class WorkflowRunner;

/// "Result" page: one row per run since the application was started, the newest on top (not saved).
/// The field above the table limits how many are shown.
class ResultTab : public QWidget {
  Q_OBJECT
 public:
  static constexpr int kMaxShown = 500, kDefaultShown = 100;

  explicit ResultTab(WorkflowRunner& runner, QWidget* parent = nullptr);

 private:
  void onRunFinished();

  ResultModel* model_;
  QTableView* table_;
  QLabel* empty_;
  QSpinBox* shown_;   // number of results to show
};

}  // namespace wm
