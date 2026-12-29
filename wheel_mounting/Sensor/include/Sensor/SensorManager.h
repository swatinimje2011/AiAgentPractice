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
  static constexpr int kMaxId = 65535;  ///< an ID has 2 bytes in the PLC telegram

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

  /// Re-creates a saved sensor with its stored serial number and Sensor ID (used when loading the
  /// configuration). Same name rules as add(); keeps the serial counter ahead of every restored serial.
  /// A stored `sensorId` below 1 (or already used by another sensor) is replaced by a new one.
  AddResult restore(const std::string& typeId, const std::string& name, const std::string& serial, int sensorId = 0);

  /// Sensor IDs are 1, 2, 3, ... and never reused, even after the sensor was deleted.
  /// `idCounter` is the last one handed out (saved with the configuration).
  int idCounter() const { return idCounter_; }
  void setIdCounter(int value) { if (value > idCounter_ && value <= kMaxId) idCounter_ = value; }  ///< keeps the larger value
  std::shared_ptr<ISensor> findById(int sensorId) const;

  /// Empty string if `text` is an acceptable Sensor ID for `sensor` (a whole number >= 1 that no other
  /// sensor has; at most kMaxId), otherwise a user-readable reason. `sensor` may keep its own ID.
  std::string validateId(const std::string& text, const ISensor* sensor = nullptr) const;
  /// Gives `sensor` the ID typed in `text`. Returns an empty string on success, otherwise the reason it was refused.
  /// The ID counter moves up when needed, so automatic IDs never collide with a chosen one.
  std::string changeId(const std::shared_ptr<ISensor>& sensor, const std::string& text);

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
  int nextId() const;  ///< ID for a new entry: counter + 1 (once 65535 is reached: the smallest free number)
  int idCounter_ = 0;
};

}  // namespace wm
