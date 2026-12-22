#pragma once
#include <atomic>
#include <string>

namespace wm {

/// A communication interface to the outside world (robot controller, PLC, ...).
/// Concrete types only describe themselves for now; protocol code comes later.
class ICommInterface {
 public:
  virtual ~ICommInterface() = default;

  virtual std::string id() const = 0;           ///< stable type key, e.g. "kuka"
  virtual std::string displayName() const = 0;  ///< shown in the GUI
  virtual std::string description() const = 0;
  virtual std::string namePrefix() const = 0;   ///< suggested names: <prefix>_1, <prefix>_2, ...
  virtual int defaultPort() const = 0;          ///< initial port for a new interface

  /// User-given instance name (unique per CommInterfaceManager).
  std::string name() const { return name_; }
  void setName(std::string n) { name_ = std::move(n); }

  /// Connection state. These simulated interfaces just switch a flag; a real driver
  /// (KUKA EKI, ABB EGM, Modbus, ...) overrides connect()/disconnect().
  virtual bool connect() { connected_ = true; return true; }
  virtual void disconnect() { connected_ = false; }
  bool isConnected() const { return connected_; }

  /// Network port of the controller (1-65535). Starts at defaultPort(); editable by the user.
  int port() const { return port_; }
  void setPort(int p) { port_ = p; }

 private:
  std::string name_;
  int port_ = 0;
  std::atomic<bool> connected_{false};
};

}  // namespace wm
