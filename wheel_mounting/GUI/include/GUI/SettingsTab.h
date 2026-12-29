#pragma once
#include <QWidget>

#include "Configuration/ConfigStore.h"

class QLabel;

namespace wm {

class PlcSimulatorProcess;
class SlideSwitch;

/// "Settings" page: options of the application itself, saved in App.json.
class SettingsTab : public QWidget {
  Q_OBJECT
 public:
  SettingsTab(AppConfig& settings, PlcSimulatorProcess& simulator, QWidget* parent = nullptr);

 signals:
  void settingsChanged();   ///< an option was changed: save the configuration

 private:
  void onSimulatorToggled(bool on);
  void updateStatus();

  AppConfig& settings_;
  PlcSimulatorProcess& simulator_;
  SlideSwitch* startSimulator_;
  QLabel* status_;   // of the simulator
};

}  // namespace wm
