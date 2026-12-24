#pragma once
#include <QString>
#include <QWidget>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#include "Communication/ICommInterface.h"
#include "Sensor/ISensor.h"

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QToolButton;

namespace wm {

class AppDetailPage;
class ApplicationManager;
class CommInterfaceManager;
class ModelManager;
class SensorManager;

/// "App" tab. An App = a name + a ZeroMeasurement (one of the captured 3D wheel models) + a sensor + a
/// communication interface. Overview (Tile or List view) <-> embedded detail page.
class AppTab : public QWidget {
  Q_OBJECT
 public:
  AppTab(ApplicationManager& apps, ModelManager& models, SensorManager& sensors, CommInterfaceManager& interfaces,
         QWidget* parent = nullptr);

  void refresh();               ///< rebuild tiles / rows
  void onSensorsChanged();      ///< Apps follow renamed sensors and forget removed ones
  void onInterfacesChanged();   ///< same for communication interfaces
  void onWorkflowUpdated();     ///< a Reset empties the preview of the App shown

 signals:
  void appsChanged();  ///< added, removed, renamed or a choice changed (needs saving)

 private:
  void onAddClicked();
  void confirmDelete(const QString& name);
  void showDetail(const QString& name);
  void showOverview();

  ApplicationManager& apps_;
  ModelManager& models_;
  SensorManager& sensors_;
  CommInterfaceManager& interfaces_;
  std::vector<std::pair<std::shared_ptr<ISensor>, std::string>> sensorSnapshot_;          // object + name last seen
  std::vector<std::pair<std::shared_ptr<ICommInterface>, std::string>> interfaceSnapshot_;

  QStackedWidget* pages_;  // 0 = overview, 1 = detail
  QStackedWidget* views_;  // 0 = tiles,    1 = list
  QListWidget* tiles_;
  QTableWidget* table_;
  AppDetailPage* detail_;
  QToolButton *tileBtn_, *listBtn_;
};

}  // namespace wm
