#pragma once
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace wm {

// ---- plain records (no dependency on other modules) ----
struct SensorRecord {
  std::string type;    ///< sensor type id, e.g. "sim_ensenso"
  std::string name;
  std::string serial;  ///< e.g. "ENS-000001"
  std::string calibration;  ///< opaque JSON text of the sensor's calibration result; empty = none
};
struct SensorConfig {
  std::vector<SensorRecord> sensors;
  std::map<std::string, int> serialCounters;  ///< last serial number handed out per prefix ("ENS" -> 3)
};
struct InterfaceRecord {
  std::string type;  ///< e.g. "kuka"
  std::string name;
  int port = 0;
};
struct AppConfig {
  int version = 1;
  std::string appName = "WheelMounting";
};

/// Reads/writes the configuration files in one directory (created on the first save):
///   Sensor.json, CommunicationInterface.json, App.json
/// Writes are atomic (temp file + rename). A load returns nullopt when the file is missing
/// (lastError() empty) or unreadable (lastError() set; the bad file is kept as <name>.corrupt).
class ConfigStore {
 public:
  static constexpr const char* kSensorFile = "Sensor.json";
  static constexpr const char* kInterfaceFile = "CommunicationInterface.json";
  static constexpr const char* kAppFile = "App.json";

  explicit ConfigStore(std::filesystem::path dir) : dir_(std::move(dir)) {}
  const std::filesystem::path& dir() const { return dir_; }

  bool saveSensors(const SensorConfig& c);
  std::optional<SensorConfig> loadSensors();

  bool saveInterfaces(const std::vector<InterfaceRecord>& v);
  std::optional<std::vector<InterfaceRecord>> loadInterfaces();

  bool saveApp(const AppConfig& c);
  std::optional<AppConfig> loadApp();

  std::string lastError() const { return error_; }

 private:
  bool writeFile(const char* fileName, const std::string& text);
  std::optional<std::string> readFile(const char* fileName);
  void quarantine(const char* fileName, const std::string& why);

  std::filesystem::path dir_;
  std::string error_;
};

}  // namespace wm
