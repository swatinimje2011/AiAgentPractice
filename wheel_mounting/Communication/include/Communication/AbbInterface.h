#pragma once
#include "Communication/ICommInterface.h"

namespace wm {

class AbbInterface : public ICommInterface {
 public:
  std::string id() const override { return "abb"; }
  std::string displayName() const override { return "ABB Robot"; }
  std::string description() const override { return "ABB robot controller (e.g. IRC5/OmniCore) - motion and I/O commands."; }
  std::string namePrefix() const override { return "ABB"; }
  int defaultPort() const override { return 6510; }  // ABB EGM (Externally Guided Motion, UDP)
};

}  // namespace wm
