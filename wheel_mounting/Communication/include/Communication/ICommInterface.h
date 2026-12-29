#pragma once
#include <atomic>
#include <deque>
#include <mutex>
#include <string>
#include <thread>

#include "Communication/PlcTelegram.h"

namespace wm {

/// A communication interface to the outside world (robot controller, PLC, ...).
/// Both directions carry one PlcTelegram ("process image"): input = PLC / robot -> app, output = app -> PLC / robot.
/// The PLC / robot (or the PLC Simulator) is the TCP server, we connect to host():port(). Each side sends its 22 bytes
/// when they change and at least every kSendMs; nothing for kSilenceMs = connection lost.
class ICommInterface {
 public:
  static constexpr int kSendMs = 100;
  static constexpr int kSilenceMs = 3000;
  static constexpr int kConnectTimeoutMs = 2000;

  ICommInterface() = default;
  virtual ~ICommInterface();
  ICommInterface(const ICommInterface&) = delete;
  ICommInterface& operator=(const ICommInterface&) = delete;

  virtual std::string id() const = 0;           ///< stable type key, e.g. "kuka"
  virtual std::string displayName() const = 0;  ///< shown in the GUI
  virtual std::string description() const = 0;
  virtual std::string namePrefix() const = 0;   ///< suggested names: <prefix>_1, <prefix>_2, ...
  virtual int defaultPort() const = 0;          ///< initial port for a new interface

  /// User-given instance name (unique per CommInterfaceManager).
  std::string name() const { return name_; }
  void setName(std::string n) { name_ = std::move(n); }

  /// Waits up to kConnectTimeoutMs for the partner. False if nothing answers: see linkError().
  bool connect();
  void disconnect();
  bool isConnected() const { return connected_; }
  /// Why connecting failed or the connection was lost; empty = no problem (also after disconnect()).
  std::string linkError() const { std::lock_guard<std::mutex> l(imageMutex_); return linkError_; }

  /// Last telegram received from / to be sent to the partner. Ignored while disconnected.
  TelegramBytes input() const { std::lock_guard<std::mutex> l(imageMutex_); return input_; }
  TelegramBytes output() const { std::lock_guard<std::mutex> l(imageMutex_); return output_; }
  void setInput(const TelegramBytes& b);
  void setOutput(const TelegramBytes& b);
  /// For the workflow: the oldest telegram not handled yet, otherwise the last one again.
  /// Short changes (a command bit that drops and comes back) are not missed this way.
  TelegramBytes nextInput();

  /// IPv4 address of the controller. Takes effect with the next connect(), like the port.
  std::string host() const { return host_; }
  bool setHost(const std::string& ipv4);   ///< false (unchanged) if it is not an IPv4 address

  /// Network port of the controller (1-65535). Starts at defaultPort(); editable by the user.
  int port() const { return port_; }
  void setPort(int p) { port_ = p; }

 private:
  std::string name_;
  int port_ = 0;
  std::string host_ = "127.0.0.1";

  bool openSocket(std::string& why);
  void exchange();                       ///< own thread: sends and receives until stopped or lost
  void stopThread();
  void clearImages();                    ///< caller holds imageMutex_

  std::atomic<bool> connected_{false}, stop_{false};
  std::thread thread_;
  int socket_ = -1;
  mutable std::mutex imageMutex_;
  TelegramBytes input_{}, output_{}, handled_{};
  std::deque<TelegramBytes> pending_;    // received, not handled yet
  std::string linkError_;
};

}  // namespace wm
