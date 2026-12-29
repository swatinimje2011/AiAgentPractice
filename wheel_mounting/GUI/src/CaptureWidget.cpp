#include "GUI/CaptureWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QThread>
#include <QTime>
#include <QVBoxLayout>

#include "GUI/AcquisitionWorker.h"
#include "GUI/CloudView.h"

namespace wm {

CaptureWidget::CaptureWidget(QWidget* parent) : QWidget(parent) {
  qRegisterMetaType<wm::CloudPtr>("wm::CloudPtr");

  grabBtn_ = new QPushButton("Grab");
  grabBtn_->setObjectName("grabButton");
  grabBtn_->setToolTip("Capture a single frame");
  scanBtn_ = new QPushButton("Scan");
  scanBtn_->setObjectName("scanButton");
  scanBtn_->setToolTip("Capture continuously");
  stopBtn_ = new QPushButton("Stop");
  stopBtn_->setObjectName("stopButton");
  stopBtn_->setToolTip("Stop scanning");
  status_ = new QLabel;
  status_->setObjectName("captureStatus");
  view_ = new CloudView;

  auto* bar = new QHBoxLayout;
  bar->addWidget(grabBtn_);
  bar->addWidget(scanBtn_);
  bar->addWidget(stopBtn_);
  bar->addSpacing(16);
  bar->addWidget(status_, 1);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(bar);
  lay->addWidget(view_, 1);

  connect(grabBtn_, &QPushButton::clicked, this, &CaptureWidget::grab);
  connect(scanBtn_, &QPushButton::clicked, this, &CaptureWidget::scan);
  connect(stopBtn_, &QPushButton::clicked, this, &CaptureWidget::stop);
  updateButtons();
}

CaptureWidget::~CaptureWidget() { destroyWorker(); }

void CaptureWidget::setSensor(std::shared_ptr<ISensor> sensor) {
  destroyWorker();
  scanning_ = false;
  sensor_ = std::move(sensor);
  status_->clear();
  view_->clear();
  updateButtons();
}

void CaptureWidget::updateState() {
  if (!sensor_ || !sensor_->isConnected()) {
    destroyWorker();
    scanning_ = false;
  }
  updateButtons();
}

void CaptureWidget::updateButtons() {
  const bool connected = sensor_ && sensor_->isConnected();
  grabBtn_->setEnabled(connected && !scanning_);
  scanBtn_->setEnabled(connected && !scanning_);
  stopBtn_->setEnabled(scanning_);
  if (!connected) {
    status_->setText("Sensor is disconnected - connect it on the Properties tab to capture.");
    view_->setMessage("Sensor is disconnected");
  } else if (!scanning_ && (status_->text().isEmpty() || status_->text().startsWith("Sensor is disconnected"))) {
    status_->setText("Ready");
    view_->setMessage("Press Grab for one frame or Scan for a live stream");
  }
}

void CaptureWidget::ensureWorker() {
  if (thread_ || !sensor_) return;
  thread_ = new QThread(this);
  worker_ = new AcquisitionWorker(sensor_);
  worker_->moveToThread(thread_);
  connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
  connect(worker_, &AcquisitionWorker::cloudReady, this, &CaptureWidget::onCloud);
  thread_->start();
}

void CaptureWidget::destroyWorker() {
  if (!thread_) return;
  QMetaObject::invokeMethod(worker_, "stop", Qt::BlockingQueuedConnection);
  thread_->quit();
  thread_->wait();
  delete thread_;
  thread_ = nullptr;
  worker_ = nullptr;
}

void CaptureWidget::grab() {
  if (!sensor_ || !sensor_->isConnected() || scanning_) return;
  ensureWorker();
  status_->setText("Grabbing...");
  QMetaObject::invokeMethod(worker_, "grabOnce", Qt::QueuedConnection);
}

void CaptureWidget::scan() {
  if (!sensor_ || !sensor_->isConnected() || scanning_) return;
  ensureWorker();
  scanning_ = true;
  frames_ = 0;
  clock_.start();
  status_->setText("Scanning...");
  QMetaObject::invokeMethod(worker_, "start", Qt::QueuedConnection);
  updateButtons();
}

void CaptureWidget::stop() {
  if (!scanning_) return;
  if (worker_) QMetaObject::invokeMethod(worker_, "stop", Qt::BlockingQueuedConnection);
  scanning_ = false;
  status_->setText("Stopped");
  updateButtons();
}

void CaptureWidget::hideEvent(QHideEvent* e) {
  stop();  // never keep scanning in the background
  QWidget::hideEvent(e);
}

void CaptureWidget::onCloud(CloudPtr cloud) {
  if (!worker_ || sender() != worker_) return;
  if (!scanning_ && status_->text() == "Stopped") return;  // late frame after Stop
  view_->setCloud(cloud);
  if (scanning_) {
    ++frames_;
    const double secs = clock_.elapsed() / 1000.0;
    status_->setText(QString("Scanning: %1 points | %2 fps")
                         .arg(cloud->size())
                         .arg(secs > 0.2 ? frames_ / secs : 0.0, 0, 'f', 1));
  } else {
    status_->setText(QString("Grabbed %1 points at %2")
                         .arg(cloud->size())
                         .arg(QTime::currentTime().toString("hh:mm:ss")));
  }
}

}  // namespace wm
