#pragma once
#include <QString>
#include <QWidget>

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QToolButton;

namespace wm {

class ApplicationManager;
class ModelDetailPage;
class ModelManager;
class SensorManager;

/// "Model" tab. Overview (Tile or List view) <-> embedded detail page of one model.
/// A model = Wheel Data + the 3D point cloud captured once with a connected, calibrated sensor.
class ModelTab : public QWidget {
  Q_OBJECT
 public:
  ModelTab(ModelManager& models, SensorManager& sensors, ApplicationManager& apps, QWidget* parent = nullptr);
  void refresh();  ///< rebuild tiles / rows (also needed when a sensor was renamed or removed)

 signals:
  void modelsChanged();  ///< added, removed, renamed, wheel data / sensor / capture changed (needs saving)

 private:
  void onAddClicked();
  void confirmDelete(const QString& name);
  void showDetail(const QString& name);
  void showOverview();

  ModelManager& models_;
  SensorManager& sensors_;
  ApplicationManager& apps_;
  QStackedWidget* pages_;  // 0 = overview, 1 = detail
  QStackedWidget* views_;  // 0 = tiles,    1 = list
  QListWidget* tiles_;
  QTableWidget* table_;
  ModelDetailPage* detail_;
  QToolButton *tileBtn_, *listBtn_;
};

}  // namespace wm
