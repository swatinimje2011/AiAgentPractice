#pragma once
#include <QWidget>
#include <memory>

#include "Communication/ICommInterface.h"

class QLabel;
class QPushButton;
class QLineEdit;
class QSpinBox;
class QTabWidget;

namespace wm {

class CommInterfaceManager;
class WorkflowRunner;
class WorkflowWidget;

/// Embedded page of one communication interface: "Properties" (editable name, type, port, connect) and,
/// when a WorkflowRunner is given, "Workflow" (telegrams and state of the running App).
class CommunicationDetailPage : public QWidget {
  Q_OBJECT
 public:
  explicit CommunicationDetailPage(CommInterfaceManager& manager, WorkflowRunner* runner = nullptr, QWidget* parent = nullptr);
  void showInterface(std::shared_ptr<ICommInterface> item);
  void updateState();   ///< shows the current connection state

 signals:
  void backRequested();
  void connectionChanged();  ///< connected / disconnected (tile status needs a refresh)
  void portChanged();  ///< the user edited the port or the IP address
  void renamed();  ///< the name was changed (tiles need a refresh)

 private:
  void onHostFinished();
  void onToggleConnection();
  void onNameEdited();
  void onNameFinished();

  CommInterfaceManager& manager_;
  std::shared_ptr<ICommInterface> item_;
  QLabel *title_, *nameError_, *type_, *description_, *status_;
  QPushButton* toggleBtn_;
  QLineEdit* name_;
  QSpinBox* port_;
  QLineEdit* host_;
  QTabWidget* tabs_;
  WorkflowWidget* workflow_ = nullptr;
};

}  // namespace wm
