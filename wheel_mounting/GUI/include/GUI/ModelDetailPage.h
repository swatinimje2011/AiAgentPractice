#pragma once
#include <QString>
#include <QWidget>
#include <memory>

#include "Model/ModelManager.h"
#include "Sensor/ISensor.h"

class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;
class QTabWidget;

namespace wm {

class ApplicationManager;
class CloudView;
class SensorManager;
class WheelDataForm;

/// Can this sensor be used to capture a model right now? (Connected, and calibrated if it needs calibration.)
struct SensorReadiness {
  bool connected = false;
  bool calibrated = false;  ///< fully calibrated, or the sensor does not need calibration
  QString problem;          ///< why not, in plain words; empty when ok()
  bool ok() const { return connected && calibrated; }
};
SensorReadiness sensorReadiness(const ISensor* sensor);   ///< null sensor: not ready

/// Embedded page of one model with two tabs:
///   Properties - editable name and Wheel Data (until captured), capture info, "Discard capture"
///   Capture    - choose the sensor (only connected + calibrated sensors are listed), Capture, preview, Save Model.
///                Once the model is valid (captured) the sensor is fixed: it is shown, not selectable.
class ModelDetailPage : public QWidget {
  Q_OBJECT
 public:
  ModelDetailPage(ModelManager& models, SensorManager& sensors, ApplicationManager& apps, QWidget* parent = nullptr);
  void showModel(std::shared_ptr<WheelModel> model);

 signals:
  void backRequested();
  void modelChanged();  ///< name, wheel data, sensor or capture changed: needs saving, tiles need a refresh

 protected:
  void showEvent(QShowEvent* e) override;  ///< sensor states may have changed on the other tabs

 private:
  void rebuildSensorCombo();
  void refreshState();
  void onNameEdited();
  void onNameFinished();
  void onWheelEdited();
  void onSensorSelected();
  void onCapture();
  void onSave();
  void onDiscard();
  std::shared_ptr<ISensor> selectedSensor() const;

  ModelManager& models_;
  SensorManager& sensors_;
  ApplicationManager& apps_;
  std::shared_ptr<WheelModel> model_;
  CloudPtr pending_;  ///< captured but not saved yet

  QTabWidget* tabs_;
  QLabel *title_, *nameError_, *wheelError_, *captureInfo_;
  QLineEdit* name_;
  WheelDataForm* wheelForm_;
  QPushButton *discardBtn_, *captureBtn_, *saveBtn_;
  QComboBox* sensorCombo_;
  QLabel *connDot_, *calDot_, *hint_, *capturedSensor_;
  QFormLayout* capForm_;
  CloudView* view_;
};

}  // namespace wm
