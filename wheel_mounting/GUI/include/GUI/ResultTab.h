#pragma once
#include <QWidget>

class QLabel;
class QTableView;

namespace wm {

class ResultModel;
class WorkflowRunner;

/// "Result" page: one row per run since the application was started, the newest on top (not saved).
class ResultTab : public QWidget {
  Q_OBJECT
 public:
  explicit ResultTab(WorkflowRunner& runner, QWidget* parent = nullptr);

 private:
  void onRunFinished();

  ResultModel* model_;
  QTableView* table_;
  QLabel* empty_;
};

}  // namespace wm
