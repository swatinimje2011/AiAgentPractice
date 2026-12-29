#include "GUI/AddSensorDialog.h"

#include "GUI/SensorImages.h"
#include "Sensor/SensorFactory.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
std::vector<ItemType> sensorTypes() {
  std::vector<ItemType> out;
  for (const auto& e : SensorFactory::instance().available()) {
    const QString id = QString::fromStdString(e.id);
    out.push_back({id, QString::fromStdString(e.displayName), QString::fromStdString(e.description),
                   sensorImage(id, 72)});
  }
  return out;
}
}  // namespace

AddSensorDialog::AddSensorDialog(const SensorManager& m, QWidget* parent)
    : AddItemDialog("Add Sensor", "Available sensors:", sensorTypes(),
                    [&m](const std::string& n) { return m.validateName(n); },
                    [&m](const std::string& typeId) { return m.suggestName(typeId); }, parent) {}

}  // namespace wm
