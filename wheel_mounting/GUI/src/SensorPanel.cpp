#include "GUI/SensorPanel.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSignalBlocker>

namespace wm {

SensorPanel::SensorPanel(QWidget* parent) : QGroupBox("Sensor parameters", parent) {
  rate_ = new QDoubleSpinBox;
  rate_->setRange(0.5, 30.0);
  rate_->setSuffix(" Hz");
  noise_ = new QDoubleSpinBox;
  noise_->setRange(0.0, 10.0);
  noise_->setSingleStep(0.25);
  noise_->setSuffix(" x nominal");

  auto* f = new QFormLayout(this);
  f->addRow("Frame rate", rate_);
  f->addRow("Noise", noise_);

  auto emitChange = [this] { emit paramsChanged(params()); };
  connect(rate_, &QDoubleSpinBox::valueChanged, this, emitChange);
  connect(noise_, &QDoubleSpinBox::valueChanged, this, emitChange);
  setParams(SensorParams{});
}

void SensorPanel::setParams(const SensorParams& p) {
  QSignalBlocker b1(rate_), b2(noise_);  // loading values is not a user edit
  rate_->setValue(p.rateHz);
  noise_->setValue(p.noiseScale);
}

SensorParams SensorPanel::params() const { return {rate_->value(), noise_->value()}; }

}  // namespace wm
