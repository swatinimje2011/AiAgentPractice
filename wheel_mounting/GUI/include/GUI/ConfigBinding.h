#pragma once
#include <string>
#include <vector>

#include "Application/ApplicationManager.h"
#include "Communication/CommInterfaceManager.h"
#include "Configuration/ConfigStore.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

namespace wm {

/// Glue between the managers and the Configuration module's JSON files.
/// Keeps Sensor / Communication / Configuration independent of each other.
class ConfigBinding {
 public:
  ConfigBinding(ConfigStore& store, SensorManager& sensors, CommInterfaceManager& interfaces, ModelManager& models,
                ApplicationManager& apps)
      : store_(store), sensors_(sensors), interfaces_(interfaces), models_(models), apps_(apps) {
    models_.setStorageDir(store_.modelsDir());   // model clouds are saved as Config/Models/<id>.pcd
  }

  /// Re-creates the saved sensors, interfaces (all start Disconnected), models and apps, and reads the settings.
  /// An App's reference to something that no longer exists is cleared (and reported).
  /// Returns human-readable problems; entries that cannot be restored are skipped.
  std::vector<std::string> restore();

  /// Writes Sensor.json, CommunicationInterface.json, Model.json, Application.json and App.json. Empty string = success.
  std::string save();

  AppConfig& settings() { return settings_; }   ///< App.json: options of the application itself

 private:
  ConfigStore& store_;
  SensorManager& sensors_;
  CommInterfaceManager& interfaces_;
  ModelManager& models_;
  ApplicationManager& apps_;
  AppConfig settings_;
};

}  // namespace wm
