#pragma once
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "Sensor/ISensor.h"

namespace wm {

/// Holds the sensors the user has added. Enforces unique, non-empty names
/// (case-insensitive) and assigns a serial number to each new sensor.
class SensorManager {
 public:
  struct AddResult {
    std::shared_ptr<ISensor> sensor;  ///< null on failure
    std::string error;                ///< set on failure
    bool ok() const { return sensor != nullptr; }
  };

  static constexpr std::size_t kMaxNameLength = 40;

  /// Empty string if the name is acceptable, otherwise a user-readable reason.
  /// `ignore`: an existing sensor whose own name may be kept (used when renaming it).
  std::string validateName(const std::string& name, const ISensor* ignore = nullptr) const;

  /// Renames `sensor`. Returns an empty string on success, otherwise the reason it was refused.
  std::string rename(const std::shared_ptr<ISensor>& sensor, const std::string& newName);

  /// Next free default name for a type, e.g. "Ensenso_1", "Ensenso_2" (skips names already taken).
  std::string suggestName(const std::string& typeId) const;

  /// Creates a sensor of type `typeId` (see SensorFactory) called `name`.
  AddResult add(const std::string& typeId, const std::string& name);

  /// Disconnects and removes the sensor. Returns false if no such sensor.
  /// Its serial number is never reused; its name becomes free again.
  bool remove(const std::string& name);

  /// Re-creates a saved sensor with its stored serial number (used when loading the configuration).
  /// Same name rules as add(); keeps the serial counter ahead of every restored serial.
  AddResult restore(const std::string& typeId, const std::string& name, const std::string& serial);

  /// Last serial number handed out per prefix ("ENS" -> 3). Saved so serials are never reused,
  /// even after the sensor that had the highest number was deleted.
  std::map<std::string, int> serialCounters() const { return serialCounters_; }
  void setSerialCounters(const std::map<std::string, int>& counters);  ///< keeps the larger value per prefix; unknown prefixes are ignored

  std::vector<std::shared_ptr<ISensor>> sensors() const { return sensors_; }
  std::vector<std::shared_ptr<ISensor>> connectedSensors() const;
  std::shared_ptr<ISensor> find(const std::string& name) const;

 private:
  std::vector<std::shared_ptr<ISensor>> sensors_;
  std::map<std::string, int> serialCounters_;  // per serial prefix
};

}  // namespace wm
