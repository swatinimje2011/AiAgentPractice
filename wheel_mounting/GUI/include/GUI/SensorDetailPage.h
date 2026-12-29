#pragma once
#include <QWidget>
#include <memory>

#include "Sensor/ISensor.h"

class QLabel;
class QLineEdit;
class QPushButton;
class QTabWidget;

namespace wm {

class CalibrationWidget;
class CaptureWidget;
class SensorManager;
class SensorPanel;

/// Embedded page for one sensor with two tabs:
///   Properties - editable name (validated), info, status, Connect/Disconnect, parameters
///   Capture    - Grab / Scan / Stop with a live window
///   Calibration - (only for sensors on the robot, e.g. Ensenso) camera + hand-eye calibration
class SensorDetailPage : public QWidget {
  Q_OBJECT
 public:
  explicit SensorDetailPage(SensorManager& manager, QWidget* parent = nullptr);
  void showSensor(std::shared_ptr<ISensor> sensor);

 signals:
  void backRequested();
  void connectionChanged();
  void calibrationChanged();  ///< a calibration result was stored in the sensor (needs saving)
  void renamed();  ///< the name or the Sensor ID was changed (tiles / lists need a refresh)

 private:
  void updateState();
  void onNameEdited();
  void onNameFinished();
  void onIdEdited();
  void onIdFinished();
  void onToggleConnection();

  SensorManager& manager_;
  std::shared_ptr<ISensor> sensor_;
  QTabWidget* tabs_;
  QLabel *title_, *nameError_, *idError_, *type_, *serial_, *description_, *status_;
  QLineEdit* sensorId_;
  QLineEdit* name_;
  QPushButton* toggleBtn_;
  SensorPanel* panel_;
  CaptureWidget* capture_;
  CalibrationWidget* calibration_;
};

}  // namespace wm
