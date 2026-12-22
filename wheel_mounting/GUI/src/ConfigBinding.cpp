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

  if (auto saved = store_.loadModels()) {
    for (const auto& r : saved->models) {
      WheelModel m;
      m.id = r.id;
      m.name = r.name;
      m.wheel = {r.rimDiameterInch, r.rimWidthInch, r.boltCount, r.boltCirclePcdMm, r.boltHoleDiameterMm, r.centreBoreMm, r.offsetEtMm};
      m.sensorName = r.sensorName;
      m.sensorSerial = r.sensorSerial;
      m.capturedAt = r.capturedAt;
      m.pointCount = r.pointCount;
      const auto res = models_.restore(m);
      if (!res.ok()) problems.push_back("Model '" + r.name + "' skipped: " + res.error);
    }
    models_.setIdCounter(saved->idCounter);
  } else if (!store_.lastError().empty()) {
    problems.push_back(store_.lastError());
  }

  if (auto saved = store_.loadApplications()) {
    for (const auto& r : *saved) {
      AppItem a{r.name, r.zeroMeasurementModelId, r.sensorName, r.interfaceName};
      const auto model = models_.findById(a.zeroMeasurementModelId);
      if (!a.zeroMeasurementModelId.empty() && !(model && model->hasCapture())) {
        problems.push_back("App '" + a.name + "': its ZeroMeasurement model no longer exists; cleared.");
        a.zeroMeasurementModelId.clear();
      }
      if (!a.sensorName.empty() && !sensors_.find(a.sensorName)) {
        problems.push_back("App '" + a.name + "': sensor '" + a.sensorName + "' no longer exists; cleared.");
        a.sensorName.clear();
      }
      if (!a.interfaceName.empty() && !interfaces_.find(a.interfaceName)) {
        problems.push_back("App '" + a.name + "': interface '" + a.interfaceName + "' no longer exists; cleared.");
        a.interfaceName.clear();
      }
      const auto res = apps_.restore(a);
      if (!res.ok()) problems.push_back("App '" + r.name + "' skipped: " + res.error);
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

  ModelConfig mc;
  for (const auto& m : models_.models())
    mc.models.push_back({m->id, m->name, m->wheel.rimDiameterInch, m->wheel.rimWidthInch, m->wheel.boltCirclePcdMm,
                         m->wheel.boltHoleDiameterMm, m->wheel.centreBoreMm, m->wheel.offsetEtMm, m->wheel.boltCount,
                         m->sensorName, m->sensorSerial, m->capturedAt, m->pointCount});
  mc.idCounter = models_.idCounter();
  if (!store_.saveModels(mc)) return store_.lastError();

  std::vector<ApplicationRecord> ac;
  for (const auto& a : apps_.apps()) ac.push_back({a->name, a->zeroMeasurementModelId, a->sensorName, a->interfaceName});
  if (!store_.saveApplications(ac)) return store_.lastError();

  if (!store_.saveApp({})) return store_.lastError();
  return {};
}

}  // namespace wm
