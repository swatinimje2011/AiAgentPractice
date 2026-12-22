#pragma once
#include <QMainWindow>
#include <QString>

#include "Communication/CommInterfaceManager.h"
#include "Configuration/ConfigStore.h"
#include "GUI/ConfigBinding.h"
#include "Sensor/SensorManager.h"

class QListWidget;
class QSplitter;
class QStackedWidget;

namespace wm {

class CommunicationTab;
class LiveViewTab;
class SensorTab;

/// Top-level window: owns the sensor list; left sidebar switches between the two pages.
class MainWindow : public QMainWindow {
  Q_OBJECT
 public:
  /// configDir: where Sensor.json, CommunicationInterface.json and App.json live.
  /// Saved sensors/interfaces are restored from it now; changes are saved to it as you go.
  explicit MainWindow(const QString& configDir, QWidget* parent = nullptr);

  const SensorManager& sensorManager() const { return manager_; }
  const CommInterfaceManager& commManager() const { return commManager_; }

 private:
  void persist();

  SensorManager manager_;
  CommInterfaceManager commManager_;
  ConfigStore store_;
  ConfigBinding binding_;
  QSplitter* splitter_;    // draggable separator between sidebar and page
  QListWidget* nav_;       // left sidebar: Live View / Sensor / Communication Interface
  QStackedWidget* pages_;  // page for the selected sidebar entry
  SensorTab* sensorTab_;
  LiveViewTab* liveTab_;
  CommunicationTab* commTab_;
};

}  // namespace wm
