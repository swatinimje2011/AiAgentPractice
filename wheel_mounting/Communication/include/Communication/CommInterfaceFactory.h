#pragma once
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "Communication/ICommInterface.h"

namespace wm {

/// Registry of the available interface types. The GUI lists whatever is registered here.
class CommInterfaceFactory {
 public:
  struct Entry {
    std::string id, displayName, description, namePrefix;
  };

  static CommInterfaceFactory& instance();

  std::vector<Entry> available() const;
  std::unique_ptr<ICommInterface> create(const std::string& id) const;

 private:
  CommInterfaceFactory();
  struct Reg {
    Entry entry;
    std::function<std::unique_ptr<ICommInterface>()> make;
  };
  std::vector<Reg> regs_;
};

}  // namespace wm
