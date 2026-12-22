#include "GUI/LiveViewTab.h"

#include <QComboBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QThread>
#include <QVBoxLayout>

#include "GUI/AcquisitionWorker.h"
#include "GUI/CloudView.h"
#include "Sensor/SensorManager.h"

namespace wm {

LiveViewTab::LiveViewTab(SensorManager& manager, QWidget* parent) : QWidget(parent), manager_(manager) {
  qRegisterMetaType<wm::CloudPtr>("wm::CloudPtr");

  combo_ = new QComboBox;
  combo_->setMinimumWidth(220);
  status_ = new QLabel;
  view_ = new CloudView;

  auto* top = new QHBoxLayout;
  top->addWidget(new QLabel("Connected sensor:"));
  top->addWidget(combo_);
  top->addStretch(1);
  top->addWidget(status_);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  lay->addWidget(view_, 1);

  connect(combo_, &QComboBox::currentIndexChanged, this, [this] {
    selected_ = manager_.find(combo_->currentData().toString().toStdString());
    updateStreaming();
  });
  refresh();
}

LiveViewTab::~LiveViewTab() { stopStreaming(); }

void LiveViewTab::setActive(bool on) {
  active_ = on;
  updateStreaming();
}

void LiveViewTab::refresh() {
  combo_->blockSignals(true);
  combo_->clear();
  int idx = -1;
  const auto connected = manager_.connectedSensors();
  for (int i = 0; i < static_cast<int>(connected.size()); ++i) {
    const QString name = QString::fromStdString(connected[i]->name());
    combo_->addItem(name, name);
    if (connected[i] == selected_) idx = i;  // same sensor, even if it was renamed
  }
  if (idx < 0 && combo_->count()) idx = 0;
  combo_->setCurrentIndex(idx);
  selected_ = idx >= 0 ? connected[idx] : nullptr;
  combo_->blockSignals(false);
  combo_->setEnabled(combo_->count() > 0);
  updateStreaming();
}

void LiveViewTab::updateStreaming() {
  view_->setMessage(combo_->count() ? "Waiting for data..."
                                    : "No connected sensors.\nConnect a sensor on the Sensor tab.");
  std::shared_ptr<ISensor> want;
  if (active_ && combo_->count()) want = manager_.find(combo_->currentData().toString().toStdString());
  if (want == current_) return;  // already streaming the right one (or nothing)

  stopStreaming();
  if (want) startStreaming(want);
}

void LiveViewTab::startStreaming(std::shared_ptr<ISensor> s) {
  current_ = s;
  thread_ = new QThread(this);
  worker_ = new AcquisitionWorker(s);
  worker_->moveToThread(thread_);
  connect(thread_, &QThread::finished, worker_, &QObject::deleteLater);
  connect(worker_, &AcquisitionWorker::cloudReady, this, &LiveViewTab::onCloud);
  thread_->start();
  QMetaObject::invokeMethod(worker_, "start", Qt::QueuedConnection);
  frames_ = 0;
  clock_.start();
}

void LiveViewTab::stopStreaming() {
  if (!thread_) return;
  QMetaObject::invokeMethod(worker_, "stop", Qt::BlockingQueuedConnection);
  thread_->quit();
  thread_->wait();
  delete thread_;
  thread_ = nullptr;
  worker_ = nullptr;
  current_.reset();
  view_->clear();
  status_->clear();
}

void LiveViewTab::onCloud(CloudPtr cloud) {
  if (!worker_ || sender() != worker_) return;  // stale frame from a stopped stream
  view_->setCloud(cloud);
  ++frames_;
  const double secs = clock_.elapsed() / 1000.0;
  if (secs > 0.5)
    status_->setText(QString("%1 pts | %2 fps").arg(cloud->size()).arg(frames_ / secs, 0, 'f', 1));
}

}  // namespace wm
