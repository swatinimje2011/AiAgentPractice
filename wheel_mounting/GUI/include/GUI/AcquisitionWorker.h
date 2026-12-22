#pragma once
#include <QObject>
#include <QTimer>
#include <memory>

#include "Sensor/ISensor.h"

Q_DECLARE_METATYPE(wm::CloudPtr)

namespace wm {

/// Lives in its own QThread; polls the sensor so the GUI never blocks.
class AcquisitionWorker : public QObject {
  Q_OBJECT
 public:
  explicit AcquisitionWorker(std::shared_ptr<ISensor> sensor, QObject* parent = nullptr);

 public slots:
  void start();
  void stop();
  void grabOnce();  ///< one frame, then emit cloudReady

 signals:
  void cloudReady(wm::CloudPtr cloud);

 private:
  void tick();
  std::shared_ptr<ISensor> sensor_;
  QTimer* timer_ = nullptr;  // created in worker thread
};

}  // namespace wm
