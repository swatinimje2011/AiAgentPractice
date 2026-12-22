#pragma once
#include <string>
#include <vector>

#include "Communication/CommInterfaceManager.h"
#include "Configuration/ConfigStore.h"
#include "Sensor/SensorManager.h"

namespace wm {

/// Glue between the managers and the Configuration module's JSON files.
/// Keeps Sensor / Communication / Configuration independent of each other.
class ConfigBinding {
 public:
  ConfigBinding(ConfigStore& store, SensorManager& sensors, CommInterfaceManager& interfaces)
      : store_(store), sensors_(sensors), interfaces_(interfaces) {}

  /// Re-creates the saved sensors and interfaces (all start Disconnected).
  /// Returns human-readable problems; entries that cannot be restored are skipped.
  std::vector<std::string> restore();

  /// Writes Sensor.json, CommunicationInterface.json and App.json. Empty string = success.
  std::string save();

 private:
  ConfigStore& store_;
  SensorManager& sensors_;
  CommInterfaceManager& interfaces_;
};

}  // namespace wm
