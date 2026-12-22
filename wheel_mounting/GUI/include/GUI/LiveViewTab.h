#pragma once
#include <QElapsedTimer>
#include <QWidget>
#include <memory>

#include "Sensor/ISensor.h"

class QComboBox;
class QLabel;
class QThread;

namespace wm {

class AcquisitionWorker;
class CloudView;
class SensorManager;

/// "Live View" tab: shows the data of one *connected* sensor. No configuration here -
/// sensors are added, connected and configured on the Sensor tab.
class LiveViewTab : public QWidget {
  Q_OBJECT
 public:
  explicit LiveViewTab(SensorManager& manager, QWidget* parent = nullptr);
  ~LiveViewTab() override;

 public slots:
  void refresh();            ///< call when sensors were added / connected / disconnected
  void setActive(bool on);   ///< stream only while this tab is visible

 private slots:
  void onCloud(wm::CloudPtr cloud);

 private:
  void updateStreaming();
  void startStreaming(std::shared_ptr<ISensor> s);
  void stopStreaming();

  SensorManager& manager_;
  QComboBox* combo_;
  QLabel* status_;
  CloudView* view_;

  std::shared_ptr<ISensor> selected_;  // remembered by identity, so a rename keeps the selection
  bool active_ = false;
  std::shared_ptr<ISensor> current_;  // sensor being streamed
  QThread* thread_ = nullptr;
  AcquisitionWorker* worker_ = nullptr;
  int frames_ = 0;
  QElapsedTimer clock_;
};

}  // namespace wm
