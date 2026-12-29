#pragma once
#include <QGroupBox>

#include "Sensor/ISensor.h"

class QDoubleSpinBox;

namespace wm {

/// Parameter editor (rate, noise). Emits the full parameter set on any change.
class SensorPanel : public QGroupBox {
  Q_OBJECT
 public:
  explicit SensorPanel(QWidget* parent = nullptr);
  void setParams(const SensorParams& p);
  SensorParams params() const;

 signals:
  void paramsChanged(wm::SensorParams p);

 private:
  QDoubleSpinBox *rate_, *noise_;
};

}  // namespace wm
