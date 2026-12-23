#pragma once
#include <QMainWindow>
#include <QString>

#include "Application/ApplicationManager.h"
#include "Communication/CommInterfaceManager.h"
#include "Configuration/ConfigStore.h"
#include "GUI/ConfigBinding.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

class QListWidget;
class QSplitter;
class QStackedWidget;

namespace wm {

class AppTab;
class CommunicationTab;
class LiveViewTab;
class ModelTab;
class ResultTab;
class SensorTab;
class WorkflowRunner;

/// Top-level window: owns the sensors, interfaces, models and apps; the left sidebar switches between the pages.
class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  /// configDir: where Sensor.json, CommunicationInterface.json, Model.json, Application.json, App.json and Models/ live.
  /// Saved sensors/interfaces are restored from it now; changes are saved to it as you go.
  explicit MainWindow(const QString& configDir, QWidget* parent = nullptr);

  const SensorManager& sensorManager() const { return manager_; }
  const CommInterfaceManager& commManager() const { return commManager_; }
  const ModelManager& modelManager() const { return modelManager_; }
  const ApplicationManager& applicationManager() const { return appManager_; }

 private:
  void persist();

  SensorManager manager_;
  CommInterfaceManager commManager_;
  ModelManager modelManager_;
  ApplicationManager appManager_;
  ConfigStore store_;
  ConfigBinding binding_;
  WorkflowRunner* workflow_;   // answers the PLC / robot, whatever page is shown
  QSplitter* splitter_;    // draggable separator between sidebar and page
  QListWidget* nav_;       // left sidebar: Live View / Sensor / Communication Interface / Model / App / Result
  QStackedWidget* pages_;  // page for the selected sidebar entry
  SensorTab* sensorTab_;
  LiveViewTab* liveTab_;
  CommunicationTab* commTab_;
  ModelTab* modelTab_;
  AppTab* appTab_;
  ResultTab* resultTab_;
};

}  // namespace wm
