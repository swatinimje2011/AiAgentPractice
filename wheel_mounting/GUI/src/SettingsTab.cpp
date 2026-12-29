#include "GUI/SettingsTab.h"

#include <QGroupBox>
#include <QLabel>
#include <QVBoxLayout>

#include "GUI/PlcSimulatorProcess.h"
#include "GUI/SlideSwitch.h"

namespace wm {

SettingsTab::SettingsTab(AppConfig& settings, PlcSimulatorProcess& simulator, QWidget* parent)
    : QWidget(parent), settings_(settings), simulator_(simulator) {
  startSimulator_ = new SlideSwitch("Start with PLC Simulator");
  startSimulator_->setObjectName("startWithPlcSimulator");
  startSimulator_->setChecked(settings_.startWithPlcSimulator);
  startSimulator_->setToolTip("On: the PLC Simulator is opened now and at every start of this application.\n"
                              "Off: it is closed. It is also closed together with this application");
  status_ = new QLabel;
  status_->setObjectName("plcSimulatorStatus");
  status_->setWordWrap(true);

  auto* box = new QGroupBox("PLC Simulator");
  auto* boxLay = new QVBoxLayout(box);
  boxLay->addWidget(startSimulator_, 0, Qt::AlignLeft);   // only the switch and its text react to a click
  boxLay->addWidget(status_);
  auto* lay = new QVBoxLayout(this);
  lay->addWidget(box);
  lay->addStretch(1);

  connect(startSimulator_, &SlideSwitch::toggled, this, &SettingsTab::onSimulatorToggled);
  connect(&simulator_, &PlcSimulatorProcess::changed, this, &SettingsTab::updateStatus);
  updateStatus();
}

void SettingsTab::onSimulatorToggled(bool on) {
  settings_.startWithPlcSimulator = on;
  if (on) simulator_.start();
  else simulator_.stop();
  updateStatus();   // an old error is gone
  emit settingsChanged();
}

void SettingsTab::updateStatus() {
  const QString error = simulator_.lastError();
  status_->setStyleSheet(!error.isEmpty() ? "color: #c0392b;" : simulator_.isRunning() ? "color: #1e8449;" : "color: #7f8c8d;");
  status_->setText(!error.isEmpty()                  ? error
                   : simulator_.isRunning()          ? "The PLC Simulator is running."
                   : settings_.startWithPlcSimulator ? "The PLC Simulator was closed. Switch the option off and on to open it again."
                                                     : "The PLC Simulator is not running.");
}

}  // namespace wm
