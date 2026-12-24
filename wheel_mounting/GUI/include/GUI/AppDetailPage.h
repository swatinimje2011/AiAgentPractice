#pragma once
#include <QString>
#include <QWidget>
#include <memory>

#include "Application/ApplicationManager.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;

namespace wm {

class CloudView;
class CommInterfaceManager;
class ModelManager;
class SensorManager;

/// Embedded page of one App: editable name, the ZeroMeasurement model (chosen from the captured
/// models), the sensor (only connected + calibrated ones are listed) and the communication interface (only connected ones), with a preview of the ZeroMeasurement cloud.
/// A Reset from the App's PLC / robot empties the preview until the next command; the saved model is not touched.
class AppDetailPage : public QWidget {
  Q_OBJECT
 public:
  AppDetailPage(ApplicationManager& apps, ModelManager& models, SensorManager& sensors, CommInterfaceManager& interfaces,
                QWidget* parent = nullptr);
  void showApp(std::shared_ptr<AppItem> app);
  void onWorkflowUpdated();   ///< a telegram or state changed: empties / restores the preview

 signals:
  void backRequested();
  void appChanged();  ///< name or a choice changed: needs saving, tiles need a refresh

 protected:
  void showEvent(QShowEvent* e) override;  ///< models / sensors / interfaces may have changed on other tabs

 private:
  void rebuildCombos();
  bool isReset() const;       ///< the App's PLC / robot sent Reset and no other command since
  void refreshPreview();      ///< empty while isReset()
  void showPreview();
  void onNameEdited();
  void onNameFinished();
  void onIdEdited();
  void onIdFinished();
  void onZeroMeasurementSelected();
  void onSensorSelected();
  void onInterfaceSelected();

  ApplicationManager& apps_;
  ModelManager& models_;
  SensorManager& sensors_;
  CommInterfaceManager& interfaces_;
  std::shared_ptr<AppItem> app_;
  bool cleared_ = false;      // the preview is empty because of a Reset

  QLabel *title_, *nameError_, *idError_, *zeroInfo_;
  QLineEdit* appId_;
  QLineEdit* name_;
  QComboBox *zeroCombo_, *sensorCombo_, *interfaceCombo_;
  CloudView* view_;
};

}  // namespace wm
