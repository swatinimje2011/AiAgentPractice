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
  int sensorId = 0;         ///< Sensor ID (>= 1); 0 = none stored (older file) -> a new one is assigned
};
struct SensorConfig {
  std::vector<SensorRecord> sensors;
  std::map<std::string, int> serialCounters;  ///< last serial number handed out per prefix ("ENS" -> 3)
  int idCounter = 0;  ///< last Sensor ID handed out (IDs are never reused)
};
struct InterfaceRecord {
  std::string type;  ///< e.g. "kuka"
  std::string name;
  int port = 0;
  std::string host = "127.0.0.1";   ///< IPv4 address of the PLC / robot
};
struct ModelRecord {
  std::string id, name;
  double rimDiameterInch = 0, rimWidthInch = 0, boltCirclePcdMm = 0, boltHoleDiameterMm = 0, centreBoreMm = 0, offsetEtMm = 0;
  int boltCount = 0;
  std::string sensorName, sensorSerial;  ///< sensor chosen for / used to capture the model
  std::string capturedAt;                ///< empty = not captured
  std::size_t pointCount = 0;            ///< the cloud itself is a PCD file in modelsDir()
};
struct ModelConfig {
  std::vector<ModelRecord> models;
  int idCounter = 0;  ///< last model id number handed out (ids are never reused)
};
struct ApplicationRecord {
  std::string name;
  std::string zeroMeasurementModelId, sensorName, interfaceName;  ///< empty = not set
  int id = 0;  ///< App ID (>= 1); 0 = none stored (older file) -> a new one is assigned
};
struct ApplicationConfig {
  std::vector<ApplicationRecord> apps;
  int idCounter = 0;  ///< last App ID handed out (IDs are never reused)
};
struct AppConfig {
  int version = 1;
  std::string appName = "WheelMounting";
  bool startWithPlcSimulator = false;  ///< Settings page: open the PLC Simulator together with the application
};

/// Reads/writes the configuration files in one directory (created on the first save):
///   Sensor.json, CommunicationInterface.json, Model.json, Application.json, App.json
/// and the sub-folder Models/ (point clouds of the models, see modelsDir())
/// Writes are atomic (temp file + rename). A load returns nullopt when the file is missing
/// (lastError() empty) or unreadable (lastError() set; the bad file is kept as <name>.corrupt).
class ConfigStore {
 public:
  static constexpr const char* kSensorFile = "Sensor.json";
  static constexpr const char* kInterfaceFile = "CommunicationInterface.json";
  static constexpr const char* kModelFile = "Model.json";
  static constexpr const char* kApplicationFile = "Application.json";
  static constexpr const char* kAppFile = "App.json";

  explicit ConfigStore(std::filesystem::path dir) : dir_(std::move(dir)) {}
  const std::filesystem::path& dir() const { return dir_; }
  std::filesystem::path modelsDir() const { return dir_ / "Models"; }   ///< <id>.pcd files, created on the first capture

  bool saveSensors(const SensorConfig& c);
  std::optional<SensorConfig> loadSensors();

  bool saveInterfaces(const std::vector<InterfaceRecord>& v);
  std::optional<std::vector<InterfaceRecord>> loadInterfaces();

  bool saveModels(const ModelConfig& c);
  std::optional<ModelConfig> loadModels();

  bool saveApplications(const ApplicationConfig& c);
  std::optional<ApplicationConfig> loadApplications();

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
