#pragma once
#include <QElapsedTimer>
#include <QWidget>
#include <memory>

#include "Sensor/ISensor.h"

class QLabel;
class QPushButton;
class QThread;

namespace wm {

class AcquisitionWorker;
class CloudView;

/// "Capture" tab of a sensor: Grab (one frame), Scan (continuous), Stop, plus a live window.
/// Scanning stops automatically when this widget is hidden or the sensor is disconnected.
class CaptureWidget : public QWidget {
  Q_OBJECT
 public:
  explicit CaptureWidget(QWidget* parent = nullptr);
  ~CaptureWidget() override;

  void setSensor(std::shared_ptr<ISensor> sensor);  ///< also resets view and state
  void updateState();                               ///< call after connect/disconnect

  bool isScanning() const { return scanning_; }

 public slots:
  void grab();
  void scan();
  void stop();

 protected:
  void hideEvent(QHideEvent* e) override;

 private slots:
  void onCloud(wm::CloudPtr cloud);

 private:
  void ensureWorker();
  void destroyWorker();
  void updateButtons();

  std::shared_ptr<ISensor> sensor_;
  QPushButton *grabBtn_, *scanBtn_, *stopBtn_;
  QLabel* status_;
  CloudView* view_;

  QThread* thread_ = nullptr;
  AcquisitionWorker* worker_ = nullptr;
  bool scanning_ = false;
  int frames_ = 0;
  QElapsedTimer clock_;
};

}  // namespace wm
