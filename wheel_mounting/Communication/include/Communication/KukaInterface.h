#pragma once
#include "Communication/ICommInterface.h"

namespace wm {

class KukaInterface : public ICommInterface {
 public:
  std::string id() const override { return "kuka"; }
  std::string displayName() const override { return "KUKA Robot"; }
  std::string description() const override { return "KUKA robot controller (e.g. KRC4/KRC5) - motion and I/O commands."; }
  std::string namePrefix() const override { return "KUKA"; }
  int defaultPort() const override { return 54600; }  // KUKA EKI (Ethernet KRL Interface)
};

}  // namespace wm
