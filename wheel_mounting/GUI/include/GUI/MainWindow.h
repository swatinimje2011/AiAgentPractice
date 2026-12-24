#pragma once
#include <QMainWindow>
#include <QString>

#include "Application/ApplicationManager.h"
#include "Communication/CommInterfaceManager.h"
#include "Configuration/ConfigStore.h"
#include "GUI/ConfigBinding.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

class QLabel;
class QListWidget;
class QSplitter;
class QStackedWidget;

namespace wm {

class AppTab;
class CommunicationTab;
class LiveViewTab;
class ModelTab;
class PlcSimulatorProcess;
class ResultTab;
class SensorTab;
class SettingsTab;
class WorkflowRunner;

/// Top-level window: owns the sensors, interfaces, models and apps; the left sidebar switches between the pages.
class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  /// configDir: where Sensor.json, CommunicationInterface.json, Model.json, Application.json, App.json and Models/ live.
  /// Saved sensors/interfaces are restored from it now; changes are saved to it as you go.
  /// plcSimulator: program opened by the option "Start with PLC Simulator"; empty = PlcSimulator.out next to this application.
  explicit MainWindow(const QString& configDir, const QString& plcSimulator = {}, QWidget* parent = nullptr);

  const SensorManager& sensorManager() const { return manager_; }
  const CommInterfaceManager& commManager() const { return commManager_; }
  const ModelManager& modelManager() const { return modelManager_; }
  const ApplicationManager& applicationManager() const { return appManager_; }

 private:
  void persist();
  void updateClock();   ///< shows the current date and time, then again when the next second starts

  SensorManager manager_;
  CommInterfaceManager commManager_;
  ModelManager modelManager_;
  ApplicationManager appManager_;
  ConfigStore store_;
  ConfigBinding binding_;
  WorkflowRunner* workflow_;   // answers the PLC / robot, whatever page is shown
  PlcSimulatorProcess* simulator_;   // closed together with this window
  QSplitter* splitter_;    // draggable separator between sidebar and page
  QListWidget* nav_;       // left sidebar: Live View / Sensor / Communication Interface / Model / App / Result / Settings
  QStackedWidget* pages_;  // page for the selected sidebar entry
  SensorTab* sensorTab_;
  LiveViewTab* liveTab_;
  CommunicationTab* commTab_;
  ModelTab* modelTab_;
  AppTab* appTab_;
  ResultTab* resultTab_;
  SettingsTab* settingsTab_;
  QLabel* clock_;          // bottom right, on every page
};

}  // namespace wm
