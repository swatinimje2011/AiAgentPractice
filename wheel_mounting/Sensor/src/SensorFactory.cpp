#include "Sensor/SensorFactory.h"

#include "Sensor/SimEnsensoSensor.h"

namespace wm {

namespace {
template <class T>
SensorFactory::Entry entryOf() {
  T s;
  return {s.id(), s.displayName(), s.description(), s.namePrefix(), s.serialPrefix()};
}
}  // namespace

SensorFactory::SensorFactory() {
  // Register new sensors here.
  regs_.push_back({entryOf<SimEnsensoSensor>(), [] { return std::make_unique<SimEnsensoSensor>(); }});
}

SensorFactory& SensorFactory::instance() {
  static SensorFactory f;
  return f;
}

std::vector<SensorFactory::Entry> SensorFactory::available() const {
  std::vector<Entry> out;
  for (const auto& r : regs_) out.push_back(r.entry);
  return out;
}

std::unique_ptr<ISensor> SensorFactory::create(const std::string& id) const {
  for (const auto& r : regs_)
    if (r.entry.id == id) return r.make();
  return nullptr;
}

}  // namespace wm
