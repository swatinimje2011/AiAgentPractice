#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Sensor/ISensor.h"

namespace wm {

/// Registry of available sensors. The GUI lists whatever is registered here,
/// so adding a sensor never requires touching GUI code.
class SensorFactory {
 public:
  struct Entry {
    std::string id, displayName, description, namePrefix, serialPrefix;
  };

  static SensorFactory& instance();

  std::vector<Entry> available() const;
  std::unique_ptr<ISensor> create(const std::string& id) const;

 private:
  SensorFactory();
  struct Reg {
    Entry entry;
    std::function<std::unique_ptr<ISensor>()> make;
  };
  std::vector<Reg> regs_;
};

}  // namespace wm
