#include "GUI/AcquisitionWorker.h"

#include <algorithm>

namespace wm {

AcquisitionWorker::AcquisitionWorker(std::shared_ptr<ISensor> sensor, QObject* parent)
    : QObject(parent), sensor_(std::move(sensor)) {}

void AcquisitionWorker::start() {
  if (!timer_) {
    timer_ = new QTimer(this);  // now owned by the worker thread
    connect(timer_, &QTimer::timeout, this, &AcquisitionWorker::tick);
  }
  timer_->start(1);
}

void AcquisitionWorker::stop() {
  if (timer_) timer_->stop();
}

void AcquisitionWorker::grabOnce() {
  if (CloudPtr c = sensor_->grabCloud()) emit cloudReady(c);
}

void AcquisitionWorker::tick() {
  CloudPtr c = sensor_->grabCloud();
  if (c) emit cloudReady(c);
  // Re-read the rate every frame so GUI changes apply immediately.
  const double hz = std::max(0.1, sensor_->params().rateHz);
  timer_->start(static_cast<int>(1000.0 / hz));
}

}  // namespace wm
