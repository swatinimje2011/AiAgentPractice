#pragma once
#include "Communication/ICommInterface.h"

namespace wm {

class Plc64Interface : public ICommInterface {
 public:
  std::string id() const override { return "plc64"; }
  std::string displayName() const override { return "64-bit PLC"; }
  std::string description() const override { return "64-bit programmable logic controller - process signals and handshakes."; }
  std::string namePrefix() const override { return "PLC"; }
  int defaultPort() const override { return 502; }  // Modbus/TCP
};

}  // namespace wm
