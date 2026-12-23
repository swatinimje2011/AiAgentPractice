#pragma once
#include <QMainWindow>
#include <array>

#include "PlcSimulator/SimulatedPlc.h"

class QCheckBox;
class QLabel;
class QPlainTextEdit;
class QProgressBar;
class QPushButton;
class QSpinBox;

namespace wm {

class BitsView;

/// Window of the PLC Simulator: server settings, commands to the application, its answers, log.
class SimulatorWindow : public QMainWindow {
  Q_OBJECT
 public:
  explicit SimulatorWindow(QWidget* parent = nullptr);
  SimulatedPlc& plc() { return plc_; }

 private:
  void refresh();
  void onStartStop();

  SimulatedPlc plc_;
  QSpinBox *port_, *appId_, *sensorId_;
  QCheckBox *others_, *oneState_;
  BitsView *sentBits_, *receivedBits_;
  QPushButton *startBtn_, *cycleBtn_, *stressBtn_;
  QSpinBox *stressCycles_, *stressDelay_, *commandDelay_;
  QProgressBar* stressBar_;
  QLabel* stressText_;
  QWidget* commands_;
  std::array<QPushButton*, 6> send_;
  std::array<QLabel*, 6> bits_, pose_;
  QLabel *status_, *ids_, *error_, *cycle_, *sentBytes_, *receivedBytes_;
  QPlainTextEdit* log_;
};

}  // namespace wm
