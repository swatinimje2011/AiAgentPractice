#pragma once
#include <QString>
#include <QWidget>

class QListWidget;
class QStackedWidget;
class QTableWidget;
class QToolButton;

namespace wm {

class SensorDetailPage;
class SensorManager;

/// "Sensor" tab. Overview page (Tile or List view) <-> embedded detail page of one sensor.
class SensorTab : public QWidget {
  Q_OBJECT
 public:
  explicit SensorTab(SensorManager& manager, QWidget* parent = nullptr);

 signals:
  void sensorsChanged();  ///< a sensor was added, or a sensor was connected/disconnected

 private slots:
  void onAddClicked();

 private:
  void refresh();
  void confirmDelete(const QString& sensorName);
  void showDetail(const QString& sensorName);
  void showOverview();

  SensorManager& manager_;
  QStackedWidget* pages_;  // 0 = overview, 1 = detail
  QStackedWidget* views_;  // 0 = tiles,    1 = list
  QListWidget* tiles_;
  QTableWidget* table_;
  SensorDetailPage* detail_;
  QToolButton *tileBtn_, *listBtn_;
};

}  // namespace wm
