#pragma once
#include <QWidget>
#include <array>
#include <memory>

#include "Communication/ICommInterface.h"

class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;

namespace wm {

class WorkflowRunner;

/// "Workflow" tab of a communication interface: the telegrams in both directions and what the app is doing.
/// The commands come from the PLC / robot or the PLC Simulator; only the wheel position is simulated here.
class WorkflowWidget : public QWidget {
  Q_OBJECT
 public:
  explicit WorkflowWidget(WorkflowRunner& runner, QWidget* parent = nullptr);
  void setInterface(std::shared_ptr<ICommInterface> item);

 public slots:
  void refresh();

 private:
  void onOffsetEdited();

  WorkflowRunner& runner_;
  std::shared_ptr<ICommInterface> item_;
  std::array<QDoubleSpinBox*, 6> offset_;   // X Y Z Yaw Pitch Roll
  std::array<QLabel*, 6> inBits_, bits_;    // state bits received / sent by the app
  std::array<QLabel*, 6> pose_;
  QLabel *state_, *error_, *ids_, *inIds_, *inBytes_, *outBytes_;
  QPlainTextEdit* log_;
};

}  // namespace wm
