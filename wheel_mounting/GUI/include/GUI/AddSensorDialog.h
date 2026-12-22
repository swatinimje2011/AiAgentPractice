#pragma once
#include "GUI/AddItemDialog.h"

namespace wm {

class SensorManager;

/// Add Sensor dialog: lists the available sensor types (with pictures).
class AddSensorDialog : public AddItemDialog {
 public:
  explicit AddSensorDialog(const SensorManager& manager, QWidget* parent = nullptr);
  QString sensorName() const { return itemName(); }
};

}  // namespace wm
