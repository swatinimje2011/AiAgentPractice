#include "Configuration/ConfigStore.h"

#include <fstream>
#include <nlohmann/json.hpp>
#include <sstream>

namespace wm {

namespace fs = std::filesystem;
using nlohmann::json;

namespace {
constexpr int kFormatVersion = 1;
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
    json e = {{"type", s.type}, {"name", s.name}, {"serial", s.serial}};
    if (!s.calibration.empty()) {
      auto cal = json::parse(s.calibration, nullptr, /*allow_exceptions=*/false);
      if (!cal.is_discarded()) e["calibration"] = std::move(cal);  // embedded as a real JSON object
    }
    j["sensors"].push_back(std::move(e));
  }
  j["serialCounters"] = c.serialCounters;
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
                           e.at("serial").get<std::string>(), e.contains("calibration") ? e["calibration"].dump() : ""});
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
  for (const auto& i : v) j["interfaces"].push_back({{"type", i.type}, {"name", i.name}, {"port", i.port}});
  return writeFile(kInterfaceFile, j.dump(2));
}

std::optional<std::vector<InterfaceRecord>> ConfigStore::loadInterfaces() {
  auto text = readFile(kInterfaceFile);
  if (!text) return std::nullopt;
  try {
    const json j = json::parse(*text);
    std::vector<InterfaceRecord> out;
    for (const auto& e : j.at("interfaces"))
      out.push_back({e.at("type").get<std::string>(), e.at("name").get<std::string>(), e.at("port").get<int>()});
    return out;
  } catch (const std::exception& e) {
    quarantine(kInterfaceFile, e.what());
    return std::nullopt;
  }
}

// ---------- App.json ----------

bool ConfigStore::saveApp(const AppConfig& c) {
  json j;
  j["version"] = c.version;
  j["appName"] = c.appName;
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
    return c;
  } catch (const std::exception& e) {
    quarantine(kAppFile, e.what());
    return std::nullopt;
  }
}

}  // namespace wm
