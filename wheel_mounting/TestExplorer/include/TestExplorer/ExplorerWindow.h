#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QMainWindow>
#include <QSet>

#include "TestExplorer/TestRunner.h"

class QButtonGroup;
class QCheckBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace wm {

/// Test Explorer: tree of module / test suite / test with the results, and the messages of the selected test.
class ExplorerWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit ExplorerWindow(QList<TestProgram> programs, QStringList buildCommand = {}, QWidget* parent = nullptr);
  TestRunner& runner() { return runner_; }

 private:
  void rebuildTree();
  void updateTest(const QString& key);
  void updateGroup(QTreeWidgetItem* group);
  void updateSummary();
  void updateButtons();
  void applyFilter();
  void showDetails();
  void showBuildLog(const QString& headline);
  void runSelected();
  void runFailed();
  void openSource();
  QSet<QString> selectedKeys() const;

  TestRunner runner_;
  QHash<QString, QTreeWidgetItem*> items_;
  QPushButton *runAll_, *runSelected_, *runFailed_, *stop_, *refresh_, *open_;
  QCheckBox* build_;
  QLineEdit* search_;
  QButtonGroup* filter_;
  QTreeWidget* tree_;
  QLabel *headline_, *status_;
  QPlainTextEdit* details_;
  QProgressBar* progress_;
  QElapsedTimer clock_;
  int planned_ = 0;
  bool showingBuild_ = false;
};

}  // namespace wm
