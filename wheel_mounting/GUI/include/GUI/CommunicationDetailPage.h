#pragma once
#include <QWidget>
#include <memory>

#include "Communication/ICommInterface.h"

class QLabel;
class QPushButton;
class QLineEdit;
class QSpinBox;

namespace wm {

class CommInterfaceManager;

/// Embedded overview page of one communication interface: editable name (validated), type, port.
class CommunicationDetailPage : public QWidget {
  Q_OBJECT
 public:
  explicit CommunicationDetailPage(CommInterfaceManager& manager, QWidget* parent = nullptr);
  void showInterface(std::shared_ptr<ICommInterface> item);

 signals:
  void backRequested();
  void connectionChanged();  ///< connected / disconnected (tile status needs a refresh)
  void portChanged();  ///< the user edited the port
  void renamed();  ///< the name was changed (tiles need a refresh)

 private:
  void updateState();
  void onToggleConnection();
  void onNameEdited();
  void onNameFinished();

  CommInterfaceManager& manager_;
  std::shared_ptr<ICommInterface> item_;
  QLabel *title_, *nameError_, *type_, *description_, *status_;
  QPushButton* toggleBtn_;
  QLineEdit* name_;
  QSpinBox* port_;
};

}  // namespace wm
