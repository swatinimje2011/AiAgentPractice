#pragma once
#include <QPixmap>
#include <QWidget>
#include <map>
#include <memory>

#include "Sensor/ISensor.h"

class QLabel;
class QPlainTextEdit;
class QPushButton;

namespace wm {

class CalibrationSession;
struct RgbImage;

/// "Calibration" tab of a sensor that is mounted on the robot (IDS Ensenso), NxView-style:
///   Step 1  camera (intrinsic + stereo) calibration from captured plate views
///   Step 2  hand-eye calibration: camera -> robot flange, from captured robot poses
/// Everything is simulated. Results are stored with the sensor (see ISensor::calibrationJson()).
class CalibrationWidget : public QWidget {
  Q_OBJECT
 public:
  explicit CalibrationWidget(QWidget* parent = nullptr);
  ~CalibrationWidget() override;

  void setSensor(std::shared_ptr<ISensor> sensor);
  void updateState();  ///< call after the sensor was connected / disconnected

 signals:
  void calibrationChanged();  ///< a new calibration result was stored in the sensor

 protected:
  bool eventFilter(QObject* o, QEvent* e) override;

 private:
  void fitImage();
  CalibrationSession& session();
  void updateButtons();
  void showResults();
  void showImage(const RgbImage& img);
  void log(const QString& text);

  void captureView();
  void calibrateCamera();
  void clearViews();
  void captureRobotPose();
  void calibrateHandEye();
  void clearPoses();
  void recalibrate();
  void storeResult();

  std::shared_ptr<ISensor> sensor_;
  // One session per sensor; the sensor is kept alive so its address cannot be reused by a new one.
  struct Entry {
    std::shared_ptr<ISensor> sensor;
    std::shared_ptr<CalibrationSession> session;
  };
  std::map<const ISensor*, Entry> sessions_;

  QLabel *hint_, *viewCount_, *cameraResult_, *poseCount_, *handEyeResult_, *image_;
  QPixmap picture_;   // last camera image in full size
  QPushButton* recalibrateBtn_;
  QPushButton *captureViewBtn_, *calibrateCameraBtn_, *clearViewsBtn_;
  QPushButton *capturePoseBtn_, *calibrateHandEyeBtn_, *clearPosesBtn_;
  QPlainTextEdit* log_;
};

}  // namespace wm
