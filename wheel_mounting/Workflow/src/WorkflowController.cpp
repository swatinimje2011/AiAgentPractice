#include "Workflow/WorkflowController.h"

#include <algorithm>
#include <cctype>
#include <cstdio>

#include "Calibration/CalibrationSession.h"

namespace wm {

namespace {
bool sameName(const std::string& a, const std::string& b) {
  return a.size() == b.size() && std::equal(a.begin(), a.end(), b.begin(), [](unsigned char x, unsigned char y) {
           return std::tolower(x) == std::tolower(y);
         });
}

WheelSpec specOf(const WheelData& w) {
  return {w.rimDiameterInch, w.boltCount, w.boltCirclePcdMm, w.boltHoleDiameterMm, w.centreBoreMm};
}

const char* commandText(std::uint8_t state) {
  switch (state) {
    case kReset: return "Reset";
    case kReady: return "Ready";
    case kPrepare: return "Prepare";
    case kScan: return "Scan";
    case kProcess: return "Process";
    case kDone: return "Done";
    default: return "Command";
  }
}
}  // namespace

const char* phaseText(WorkflowController::Phase p) {
  switch (p) {
    case WorkflowController::Phase::Idle: return "Reset - no App is running";
    case WorkflowController::Phase::Ready: return "Ready";
    case WorkflowController::Phase::Prepared: return "Prepared";
    case WorkflowController::Phase::Scanned: return "Scanned";
    case WorkflowController::Phase::Processing: return "Processing";
    default: return "Done";
  }
}

WorkflowController::Failure WorkflowController::notReady(const ISensor& s) {
  if (!s.isConnected()) return {ErrorCode::SensorConnectionError, "sensor '" + s.name() + "' is not connected"};
  if (s.supportsCalibration() && CalibrationSession::levelOf(s.calibrationJson()) != CalibrationLevel::Full)
    return {ErrorCode::SensorIsNotCalibrated, "sensor '" + s.name() + "' is not fully calibrated"};
  return {};
}

void WorkflowController::reportConnectionLost() {
  error_ = "The connection to the PLC / robot was lost, the App was stopped.";
  out_.error = static_cast<std::uint16_t>(ErrorCode::ConnectionLost);
}

void WorkflowController::drop() {
  app_.reset();
  sensor_.reset();
  lastScan_.reset();
  cloud_.reset();
  reference_ = {};
  out_ = {};
}

void WorkflowController::answer(std::uint8_t state) {
  error_.clear();
  out_.state = state;
  out_.error = 0;
}

void WorkflowController::refuse(const std::string& command, const Failure& f) {
  error_ = command + " refused: " + f.why + ".";
  out_.state = kNoState;
  out_.error = static_cast<std::uint16_t>(f.code);
  out_.pose = {};   // never leave an old result next to a failed command
  log("Error " + std::to_string(out_.error) + " " + errorName(out_.error) + " - " + error_);
  if (f.code != ErrorCode::InvalidCommand) endRun(f.code);
}

void WorkflowController::startRun() {
  running_ = true;
  runStart_ = std::chrono::steady_clock::now();
}

void WorkflowController::endRun(ErrorCode error) {
  RunResult r;
  r.appId = runAppId_;
  r.sensorId = runSensorId_;
  r.error = error;
  if (r.ok()) r.pose = out_.pose;
  r.cycleMs = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - runStart_).count();
  r.finishedAt = std::chrono::system_clock::now();
  running_ = false;
  if (onRun) onRun(r);
}

PlcTelegram WorkflowController::step(const PlcTelegram& in, const std::string& interfaceName) {
  // Prepare carries the IDs: changing them while the bit stays set is a new command.
  const bool isNew = in.state != last_.state ||
                     (in.state == kPrepare && (in.appId != last_.appId || in.sensorId != last_.sensorId));
  last_ = in;
  const bool command = isNew && in.state != kNoState;

  // Reset wins over everything, also when other bits are set by mistake.
  if (command && (in.state & kReset)) {
    drop();
    phase_ = Phase::Idle;
    startRun();
    answer(kReset);
    log("Reset: no App is running.");
    return out_;
  }

  // Started by the previous step, so the PLC could see the Process bit in between.
  if (phase_ == Phase::Processing) {
    if (const Failure err = process(); !err) {
      phase_ = Phase::Done;
      answer(kDone);
      endRun(ErrorCode::None);
    } else {
      phase_ = Phase::Prepared;   // a new Scan may help
      cloud_.reset();
      refuse("Process", err);
    }
    if (command) last_ = {};      // handle the new command in the next step, after this answer was sent
    return out_;
  }
  if (!command) return out_;

  const std::string name = commandText(in.state);
  switch (in.state) {
    case kReady:
      if (!running_ || phase_ != Phase::Idle) startRun();   // otherwise the run began with the Reset before
      drop();
      phase_ = Phase::Ready;
      answer(kReady);
      log("Ready.");
      break;

    case kPrepare: {
      if (phase_ == Phase::Idle) { refuse(name, {ErrorCode::InvalidCommand, "send Ready first"}); break; }
      if (!running_ || phase_ != Phase::Ready) startRun();
      runAppId_ = in.appId;
      runSensorId_ = in.sensorId;
      drop();
      phase_ = Phase::Ready;
      if (const Failure err = prepare(in, interfaceName)) { drop(); refuse(name, err); break; }
      phase_ = Phase::Prepared;
      answer(kPrepare);
      break;
    }

    case kScan: {
      if (!app_) { refuse(name, {ErrorCode::InvalidCommand, "no App is prepared"}); break; }
      if (!running_) startRun();   // next wheel of the same App
      cloud_.reset();
      lastScan_.reset();
      out_.pose = {};
      phase_ = Phase::Prepared;
      if (const Failure err = scan()) { refuse(name, err); break; }
      phase_ = Phase::Scanned;
      answer(kScan);
      break;
    }

    case kProcess:
      if (phase_ != Phase::Scanned) { refuse(name, {ErrorCode::InvalidCommand, "there is no new scan"}); break; }
      phase_ = Phase::Processing;
      answer(kProcess);
      log("Processing...");
      break;

    case kDone:
      if (phase_ != Phase::Done) { refuse(name, {ErrorCode::InvalidCommand, "there is no result yet"}); break; }
      answer(kDone);   // the result is still in out_
      log("Done: the PLC has taken the result.");
      break;

    default:
      refuse(name, {ErrorCode::InvalidCommand, "more than one state bit is set"});
  }
  return out_;
}

WorkflowController::Failure WorkflowController::prepare(const PlcTelegram& in, const std::string& interfaceName) {
  const auto app = apps_.findById(in.appId);
  if (!app) return {ErrorCode::AppIDNotFound, "there is no App with ID " + std::to_string(in.appId)};
  const auto sensor = sensors_.findById(in.sensorId);
  if (!sensor) return {ErrorCode::SensorIDNotFound, "there is no sensor with ID " + std::to_string(in.sensorId)};
  if (!app->interfaceName.empty() && !sameName(app->interfaceName, interfaceName))
    return {ErrorCode::PrepareFailed, "App '" + app->name + "' belongs to interface '" + app->interfaceName + "'"};
  if (!app->sensorName.empty() && sensors_.find(app->sensorName) != sensor)
    return {ErrorCode::PrepareFailed, "App '" + app->name + "' uses sensor '" + app->sensorName + "', not '" + sensor->name() + "'"};
  if (const Failure err = notReady(*sensor)) return err;

  const auto model = models_.findById(app->zeroMeasurementModelId);
  if (!model || !model->hasCapture()) return {ErrorCode::ZeroMeasurementNotPresent, "App '" + app->name + "' has no ZeroMeasurement"};
  const auto cloud = models_.cloud(model);
  if (!cloud) return {ErrorCode::ZeroMeasurementNotPresent, "the ZeroMeasurement '" + model->name + "' could not be read"};
  reference_ = measureWheel(*cloud, model->wheel);
  if (!reference_.ok()) return {ErrorCode::PrepareFailed, "ZeroMeasurement '" + model->name + "': " + reference_.error};

  app_ = app;
  sensor_ = sensor;
  wheel_ = model->wheel;
  out_.appId = in.appId;
  out_.sensorId = in.sensorId;
  log("Prepared: App '" + app->name + "' (ID " + std::to_string(in.appId) + "), sensor '" + sensor->name() + "' (ID " +
      std::to_string(in.sensorId) + "), ZeroMeasurement '" + model->name + "'.");
  if (!model->sensorSerial.empty() && model->sensorSerial != sensor->serialNumber())
    log("Note: the ZeroMeasurement was captured with another sensor (" + model->sensorSerial + ").");
  return {};
}

WorkflowController::Failure WorkflowController::scan() {
  if (const Failure err = notReady(*sensor_)) return err;
  sensor_->setWheelUnderTest(specOf(wheel_));   // simulation only; a real sensor ignores both
  sensor_->setWheelOffset(offset_);
  cloud_ = sensor_->grabCloud();
  sensor_->setWheelOffset({});                  // Live View and model captures see the wheel in its nominal place
  if (!cloud_ || cloud_->empty()) { cloud_.reset(); return {ErrorCode::SensorGrabFailed, "the sensor returned no data"}; }
  lastScan_ = cloud_;
  log("Scanned: " + std::to_string(cloud_->size()) + " points.");
  return {};
}

WorkflowController::Failure WorkflowController::process() {
  const WheelPose found = measureWheel(*cloud_, wheel_);
  if (!found.ok()) return {ErrorCode::ProcessingFailed, found.error};
  const PoseDiff d = poseDifference(reference_, found);
  if (!fitsTelegram(d)) return {ErrorCode::InvalidResult, "the pose difference does not fit into the telegram"};
  out_.pose = d;
  char buf[200];
  std::snprintf(buf, sizeof buf, "Done: X %.1f  Y %.1f  Z %.1f mm   Yaw %.2f  Pitch %.2f  Roll %.2f deg.", d.xMm, d.yMm, d.zMm,
                d.yawDeg, d.pitchDeg, d.rollDeg);
  log(buf);
  return {};
}

}  // namespace wm
