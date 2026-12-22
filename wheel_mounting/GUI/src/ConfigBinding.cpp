#include "GUI/ConfigBinding.h"

namespace wm {

std::vector<std::string> ConfigBinding::restore() {
  std::vector<std::string> problems;

  if (auto saved = store_.loadSensors()) {
    for (const auto& r : saved->sensors) {
      const auto res = sensors_.restore(r.type, r.name, r.serial);
      if (!res.ok()) problems.push_back("Sensor '" + r.name + "' skipped: " + res.error);
      else res.sensor->setCalibrationJson(r.calibration);
    }
    sensors_.setSerialCounters(saved->serialCounters);
  } else if (!store_.lastError().empty()) {
    problems.push_back(store_.lastError());
  }

  if (auto saved = store_.loadInterfaces()) {
    for (const auto& r : *saved) {
      const auto res = interfaces_.add(r.type, r.name);
      if (!res.ok()) {
        problems.push_back("Interface '" + r.name + "' skipped: " + res.error);
        continue;
      }
      if (r.port >= 1 && r.port <= 65535) res.item->setPort(r.port);  // otherwise keep the type's default
    }
  } else if (!store_.lastError().empty()) {
    problems.push_back(store_.lastError());
  }
  return problems;
}

std::string ConfigBinding::save() {
  SensorConfig sc;
  for (const auto& s : sensors_.sensors()) sc.sensors.push_back({s->id(), s->name(), s->serialNumber(), s->calibrationJson()});
  sc.serialCounters = sensors_.serialCounters();
  if (!store_.saveSensors(sc)) return store_.lastError();

  std::vector<InterfaceRecord> ic;
  for (const auto& i : interfaces_.interfaces()) ic.push_back({i->id(), i->name(), i->port()});
  if (!store_.saveInterfaces(ic)) return store_.lastError();

  if (!store_.saveApp({})) return store_.lastError();
  return {};
}

}  // namespace wm
