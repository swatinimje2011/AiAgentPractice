#include "Configuration/ConfigStore.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace wm {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
constexpr int kFormatVersion = 1;

/// An ID stored in a file: a whole number 1 ... 65535 (2 bytes in the PLC telegram), otherwise 0 (= missing / invalid, the manager assigns a new one).
int positiveInt(const nlohmann::json& j, const char* key) {
  if (!j.is_object() || !j.contains(key) || !j[key].is_number_integer()) return 0;
  const long long v = j[key].get<long long>();
  return (v >= 1 && v <= 65535) ? static_cast<int>(v) : 0;
}
}

// ---------- file helpers ----------

bool ConfigStore::writeFile(const char* fileName, const std::string& text) {
  error_.clear();
  std::error_code ec;
  fs::create_directories(dir_, ec);  // the Config folder appears with the first save
  if (ec) {
    error_ = "Cannot create '" + dir_.string() + "': " + ec.message();
    return false;
  }
  const fs::path target = dir_ / fileName;
  const fs::path tmp = dir_ / (std::string(fileName) + ".tmp");
  {
    std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
    out << text << '\n';
    out.flush();
    if (!out) {
      error_ = "Cannot write '" + tmp.string() + "'";
      return false;
    }
  }
  fs::rename(tmp, target, ec);  // atomic replace: a crash never leaves a half-written file
  if (ec) {
    error_ = "Cannot replace '" + target.string() + "': " + ec.message();
    return false;
  }
  return true;
}

std::optional<std::string> ConfigStore::readFile(const char* fileName) {
  error_.clear();
  std::ifstream in(dir_ / fileName, std::ios::binary);
  if (!in) return std::nullopt;  // missing: not an error
  std::ostringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

void ConfigStore::quarantine(const char* fileName, const std::string& why) {
  error_ = std::string(fileName) + " is unreadable (" + why + "); it was kept as " + fileName + ".corrupt";
  std::error_code ec;
  fs::rename(dir_ / fileName, dir_ / (std::string(fileName) + ".corrupt"), ec);
}

// ---------- Sensor.json ----------

bool ConfigStore::saveSensors(const SensorConfig& c) {
  json j;
  j["version"] = kFormatVersion;
  j["sensors"] = json::array();
  for (const auto& s : c.sensors) {
    json e = {{"type", s.type}, {"name", s.name}, {"serial", s.serial}, {"id", s.sensorId}};
    if (!s.calibration.empty()) {
      auto cal = json::parse(s.calibration, nullptr, /*allow_exceptions=*/false);
      if (!cal.is_discarded()) e["calibration"] = std::move(cal);  // embedded as a real JSON object
    }
    j["sensors"].push_back(std::move(e));
  }
  j["serialCounters"] = c.serialCounters;
  j["idCounter"] = c.idCounter;
  return writeFile(kSensorFile, j.dump(2));
}

std::optional<SensorConfig> ConfigStore::loadSensors() {
  auto text = readFile(kSensorFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    SensorConfig c;
    for (const auto& e : j.at("sensors"))
      c.sensors.push_back({e.at("type").get<std::string>(), e.at("name").get<std::string>(),
                           e.at("serial").get<std::string>(), e.contains("calibration") ? e["calibration"].dump() : "",
                           positiveInt(e, "id")});
    c.idCounter = positiveInt(j, "idCounter");
    if (j.contains("serialCounters")) c.serialCounters = j["serialCounters"].get<std::map<std::string, int>>();
    return c;
  } catch (const std::exception& e) {
    quarantine(kSensorFile, e.what());
    return std::nullopt;
  }
}

// ---------- CommunicationInterface.json ----------

bool ConfigStore::saveInterfaces(const std::vector<InterfaceRecord>& v) {
  json j;
  j["version"] = kFormatVersion;
  j["interfaces"] = json::array();
  for (const auto& i : v) j["interfaces"].push_back({{"type", i.type}, {"name", i.name}, {"port", i.port}, {"host", i.host}});
  return writeFile(kInterfaceFile, j.dump(2));
}

std::optional<std::vector<InterfaceRecord>> ConfigStore::loadInterfaces() {
  auto text = readFile(kInterfaceFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    std::vector<InterfaceRecord> out;
    for (const auto& e : j.at("interfaces"))
      out.push_back({e.at("type").get<std::string>(), e.at("name").get<std::string>(), e.at("port").get<int>(),
                     e.value("host", "127.0.0.1")});
    return out;
  } catch (const std::exception& e) {
    quarantine(kInterfaceFile, e.what());
    return std::nullopt;
  }
}

// ---------- Model.json ----------

bool ConfigStore::saveModels(const ModelConfig& c) {
  json j;
  j["version"] = kFormatVersion;
  j["idCounter"] = c.idCounter;
  j["models"] = json::array();
  for (const auto& m : c.models)
    j["models"].push_back({{"id", m.id}, {"name", m.name},
                           {"wheel", {{"rimDiameterInch", m.rimDiameterInch}, {"rimWidthInch", m.rimWidthInch},
                                      {"boltCount", m.boltCount}, {"boltCirclePcdMm", m.boltCirclePcdMm},
                                      {"boltHoleDiameterMm", m.boltHoleDiameterMm}, {"centreBoreMm", m.centreBoreMm},
                                      {"offsetEtMm", m.offsetEtMm}}},
                           {"sensorName", m.sensorName}, {"sensorSerial", m.sensorSerial},
                           {"capturedAt", m.capturedAt}, {"pointCount", m.pointCount}});
  return writeFile(kModelFile, j.dump(2));
}

std::optional<ModelConfig> ConfigStore::loadModels() {
  auto text = readFile(kModelFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    ModelConfig c;
    c.idCounter = j.value("idCounter", 0);
    for (const auto& e : j.at("models")) {
      ModelRecord m;
      m.id = e.at("id").get<std::string>();
      m.name = e.at("name").get<std::string>();
      const auto& w = e.at("wheel");
      m.rimDiameterInch = w.at("rimDiameterInch"); m.rimWidthInch = w.at("rimWidthInch");
      m.boltCount = w.at("boltCount"); m.boltCirclePcdMm = w.at("boltCirclePcdMm");
      m.boltHoleDiameterMm = w.at("boltHoleDiameterMm"); m.centreBoreMm = w.at("centreBoreMm");
      m.offsetEtMm = w.at("offsetEtMm");
      m.sensorName = e.value("sensorName", ""); m.sensorSerial = e.value("sensorSerial", "");
      m.capturedAt = e.value("capturedAt", ""); m.pointCount = e.value("pointCount", std::size_t{0});
      c.models.push_back(std::move(m));
    }
    return c;
  } catch (const std::exception& e) {
    quarantine(kModelFile, e.what());
    return std::nullopt;
  }
}

// ---------- Application.json ----------

bool ConfigStore::saveApplications(const ApplicationConfig& c) {
  json j;
  j["version"] = kFormatVersion;
  j["idCounter"] = c.idCounter;
  j["applications"] = json::array();
  for (const auto& a : c.apps)
    j["applications"].push_back({{"id", a.id}, {"name", a.name}, {"zeroMeasurementModelId", a.zeroMeasurementModelId},
                                 {"sensorName", a.sensorName}, {"interfaceName", a.interfaceName}});
  return writeFile(kApplicationFile, j.dump(2));
}

std::optional<ApplicationConfig> ConfigStore::loadApplications() {
  auto text = readFile(kApplicationFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    ApplicationConfig out;
    out.idCounter = positiveInt(j, "idCounter");
    for (const auto& e : j.at("applications"))
      out.apps.push_back({e.at("name").get<std::string>(), e.value("zeroMeasurementModelId", ""), e.value("sensorName", ""),
                          e.value("interfaceName", ""), positiveInt(e, "id")});
    return out;
  } catch (const std::exception& e) {
    quarantine(kApplicationFile, e.what());
    return std::nullopt;
  }
}

// ---------- App.json ----------

bool ConfigStore::saveApp(const AppConfig& c) {
  json j;
  j["version"] = c.version;
  j["appName"] = c.appName;
  j["startWithPlcSimulator"] = c.startWithPlcSimulator;
  return writeFile(kAppFile, j.dump(2));
}

std::optional<AppConfig> ConfigStore::loadApp() {
  auto text = readFile(kAppFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    AppConfig c;
    c.version = j.at("version").get<int>();
    c.appName = j.at("appName").get<std::string>();
    c.startWithPlcSimulator = j.value("startWithPlcSimulator", false);   // not in older files
    return c;
  } catch (const std::exception& e) {
    quarantine(kAppFile, e.what());
    return std::nullopt;
  }
}

}  // namespace wm
