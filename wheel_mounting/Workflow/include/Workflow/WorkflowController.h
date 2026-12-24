#pragma once
#include <chrono>
#include <functional>
#include <memory>
#include <string>

#include "Application/ApplicationManager.h"
#include "Communication/PlcTelegram.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"
#include "Workflow/WheelPose.h"

namespace wm {

/// One finished run.
struct RunResult {
  std::uint16_t appId = 0, sensorId = 0;      ///< as requested with Prepare
  ErrorCode error = ErrorCode::None;          ///< why it failed
  PoseDiff pose;                              ///< only when ok()
  long long cycleMs = 0;                      ///< first command of the run (Reset, if sent) -> result, with the PLC's pauses
  std::chrono::system_clock::time_point finishedAt;   ///< date and time of the result
  bool ok() const { return error == ErrorCode::None; }
};

/// Reacts to the telegrams of ONE communication interface (PLC or robot) and runs the requested App.
///
///   PLC -> app    app -> PLC                    what the app does
///   Reset         Reset                         drops everything, no App is running
///   Ready         Ready                         -
///   Prepare       Prepare ("Prepared")          selects App + Sensor by their IDs and checks both
///   Scan          Scan ("Scanned")              one scan with the sensor
///   Process       Process, then Done + result   compares the scan with the ZeroMeasurement
///   Done          Done + result                 keeps the result until the next command
///
/// Commands: exactly one bit. A new command is acted on once, when it appears; no bit = no command, the last answer
/// stays. A refused command is answered with no state bit and an ErrorCode, details are in lastError(); the PLC may
/// send another command right away.
class WorkflowController {
 public:
  enum class Phase { Idle, Ready, Prepared, Scanned, Processing, Done };

  WorkflowController(ApplicationManager& apps, ModelManager& models, SensorManager& sensors)
      : apps_(apps), models_(models), sensors_(sensors) {}

  /// Call cyclically with the last telegram received; returns the telegram to send.
  /// `interfaceName`: where the telegram came from (an App only runs on its own interface).
  PlcTelegram step(const PlcTelegram& in, const std::string& interfaceName);

  /// Call on a new controller when the previous connection broke: the PLC gets ConnectionLost until its next command.
  void reportConnectionLost();

  Phase phase() const { return phase_; }
  std::string lastError() const { return error_; }     ///< why the last command was refused; empty = accepted
  std::string appName() const { return app_ ? app_->name : std::string(); }  ///< running App; empty = none

  /// The scan of the running job, also after processing (or its failure); null before Scan and after Reset / Ready / Prepare.
  CloudPtr lastScan() const { return lastScan_; }

  /// Simulation only: where the wheel is during the next scans, relative to its place in the ZeroMeasurement.
  void setSimulatedOffset(const WheelOffset& o) { offset_ = o; }
  WheelOffset simulatedOffset() const { return offset_; }

  std::function<void(const std::string&)> onLog;   ///< one line per event
  /// A run ended: Done with a result, or Prepare, Scan or Process failed.
  /// Commands in the wrong order (InvalidCommand) are not runs.
  std::function<void(const RunResult&)> onRun;

 private:
  struct Failure {
    ErrorCode code = ErrorCode::None;
    std::string why;
    explicit operator bool() const { return code != ErrorCode::None; }
  };
  static Failure notReady(const ISensor& s);
  Failure prepare(const PlcTelegram& in, const std::string& interfaceName);
  Failure scan();
  Failure process();
  void drop();                             ///< no App is running any more
  void answer(std::uint8_t state);         ///< accepted: sets the state bit to send
  void refuse(const std::string& command, const Failure& f);
  void startRun();                         ///< the cycle time counts from here
  void endRun(ErrorCode error);
  void log(const std::string& text) const { if (onLog) onLog(text); }

  ApplicationManager& apps_;
  ModelManager& models_;
  SensorManager& sensors_;

  Phase phase_ = Phase::Idle;
  PlcTelegram last_;     // last command seen
  PlcTelegram out_;
  std::string error_;
  WheelOffset offset_;
  bool running_ = false;                       // a run has started and has no result yet
  std::chrono::steady_clock::time_point runStart_;
  std::uint16_t runAppId_ = 0, runSensorId_ = 0;

  // Fixed by Prepare, so later edits in the GUI do not change a running App.
  std::shared_ptr<AppItem> app_;
  std::shared_ptr<ISensor> sensor_;
  WheelData wheel_;
  WheelPose reference_;
  CloudPtr cloud_;      // for Process
  CloudPtr lastScan_;   // for display
};

const char* phaseText(WorkflowController::Phase p);

}  // namespace wm
