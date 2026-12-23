#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "Workflow/WorkflowController.h"

using namespace wm;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static bool near(const PoseDiff& d, const WheelOffset& o, double mm, double deg) {
  const bool ok = std::abs(d.xMm - o.xMm) < mm && std::abs(d.yMm - o.yMm) < mm && std::abs(d.zMm - o.zMm) < mm &&
                  std::abs(d.yawDeg - o.yawDeg) < deg && std::abs(d.pitchDeg - o.pitchDeg) < deg && std::abs(d.rollDeg - o.rollDeg) < deg;
  if (!ok)
    std::printf("  got  %.2f %.2f %.2f mm  %.3f %.3f %.3f deg\n  want %.2f %.2f %.2f mm  %.3f %.3f %.3f deg\n", d.xMm, d.yMm, d.zMm,
                d.yawDeg, d.pitchDeg, d.rollDeg, o.xMm, o.yMm, o.zMm, o.yawDeg, o.pitchDeg, o.rollDeg);
  return ok;
}

int main() {
  SensorManager sensors;
  auto cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
  auto cam2 = sensors.add("sim_ensenso", "Ensenso_2").sensor;
  cam->connect();

  // ---- measuring: known displacements of the simulated wheel come back ----
  const std::vector<WheelData> wheels = {{}, {15, 6, 4, 100, 14, 56.1, 40}, {20, 9, 6, 139.7, 14, 106.1, 20}, {24, 14, 8, 170, 20, 125, 0}, {16, 6, 3, 98, 15, 58.1, 30}};
  const std::vector<WheelOffset> moves = {{}, {10, -5, 20, 0, 0, 0}, {0, 0, 0, 12, 0, 0}, {-15, 8, -30, -8, 3, -4}, {25, 25, 40, 5, -5, 5}};
  double worstMm = 0, worstDeg = 0;
  for (const auto& w : wheels) {
    CHECK(validate(w).empty());
    cam->setWheelUnderTest({w.rimDiameterInch, w.boltCount, w.boltCirclePcdMm, w.boltHoleDiameterMm, w.centreBoreMm});
    const WheelPose ref = measureWheel(*cam->grabCloud(), w);
    CHECK(ref.ok());
    if (!ref.ok()) { std::printf("  %s: %s\n", describe(w).c_str(), ref.error.c_str()); continue; }
    for (const auto& o : moves) {
      cam->setWheelOffset(o);
      const WheelPose p = measureWheel(*cam->grabCloud(), w);
      CHECK(p.ok());
      if (!p.ok()) { std::printf("  %s: %s\n", describe(w).c_str(), p.error.c_str()); continue; }
      const PoseDiff d = poseDifference(ref, p);
      CHECK(near(d, o, 0.7, 0.4));
      worstMm = std::max({worstMm, std::abs(d.xMm - o.xMm), std::abs(d.yMm - o.yMm), std::abs(d.zMm - o.zMm)});
      worstDeg = std::max({worstDeg, std::abs(d.yawDeg - o.yawDeg), std::abs(d.pitchDeg - o.pitchDeg), std::abs(d.rollDeg - o.rollDeg)});
    }
    cam->setWheelOffset({});
  }
  std::printf("largest measuring error: %.2f mm, %.2f deg\n", worstMm, worstDeg);

  const WheelData w5;   // 5 x 112
  cam->setWheelUnderTest({});
  const auto refCloud = cam->grabCloud();
  const WheelPose ref = measureWheel(*refCloud, w5);
  cam->setWheelOffset({0, 0, 0, 70, 0, 0});   // 5 equal holes: a turn of 70 looks like one of -2 degrees
  CHECK(near(poseDifference(ref, measureWheel(*cam->grabCloud(), w5)), {0, 0, 0, -2, 0, 0}, 0.7, 0.4));
  cam->setWheelOffset({});
  WheelData w4 = w5; w4.boltCount = 4;
  CHECK(!measureWheel(*refCloud, w4).ok());                             // another wheel than expected
  CHECK(!measureWheel({}, w5).ok());

  // ---- the state machine ----
  ModelManager models;
  ApplicationManager apps;
  auto model = models.add("Wheel_1", w5).model;
  CHECK(models.storeCapture(model, refCloud, cam->name(), cam->serialNumber()).empty());
  auto app = apps.add("App_1").app;
  apps.setZeroMeasurement(app, model->id);
  apps.setSensor(app, "ensenso_1");
  apps.setInterface(app, "Main PLC");

  WorkflowController c(apps, models, sensors);
  std::vector<std::string> lines;
  c.onLog = [&](const std::string& s) { lines.push_back(s); };
  const auto send = [&](std::uint8_t state, int appId = 0, int sensorId = 0, const char* from = "Main PLC") {
    PlcTelegram t;
    t.state = state; t.appId = static_cast<std::uint16_t>(appId); t.sensorId = static_cast<std::uint16_t>(sensorId);
    return c.step(t, from);
  };
  const auto refused = [&](const PlcTelegram& t, const char* why, ErrorCode code) {
    const bool ok = t.state == kNoState && t.error == static_cast<std::uint16_t>(code) && c.lastError().find(why) != std::string::npos;
    if (!ok) std::printf("  state %d, error %d, text: %s\n", t.state, t.error, c.lastError().c_str());
    return ok;
  };
  using P = WorkflowController::Phase;

  PlcTelegram t0;
  CHECK(send(kNoState).state == kNoState && c.phase() == P::Idle && lines.empty());
  CHECK(refused(send(kPrepare, 1, 1), "send Ready first", ErrorCode::InvalidCommand));
  CHECK(refused(send(kScan), "no App is prepared", ErrorCode::InvalidCommand));
  CHECK(refused(send(kDone), "no result", ErrorCode::InvalidCommand));
  t0 = send(kReset);
  CHECK(t0.state == kReset && t0.error == 0 && c.lastError().empty());                // an accepted command clears the error
  CHECK(send(kReady).state == kReady && c.phase() == P::Ready);

  CHECK(refused(send(kPrepare, 9, 1), "no App with ID 9", ErrorCode::AppIDNotFound));
  CHECK(refused(send(kPrepare, 1, 9), "no sensor with ID 9", ErrorCode::SensorIDNotFound));        // IDs changed while the bit stayed set
  CHECK(refused(send(kPrepare, 1, 2), "uses sensor", ErrorCode::PrepareFailed));
  CHECK(refused(send(kPrepare, 1, 1), "not fully calibrated", ErrorCode::SensorIsNotCalibrated));
  CHECK(c.appName().empty());
  cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  send(kNoState);
  CHECK(refused(send(kPrepare, 1, 1, "KUKA_1"), "belongs to interface", ErrorCode::PrepareFailed));
  send(kNoState);
  apps.setZeroMeasurement(app, "");
  CHECK(refused(send(kPrepare, 1, 1), "no ZeroMeasurement", ErrorCode::ZeroMeasurementNotPresent));
  apps.setZeroMeasurement(app, model->id);
  send(kNoState);
  auto t = send(kPrepare, 1, 1);
  CHECK(t.state == kPrepare && t.appId == 1 && t.sensorId == 1 && c.appName() == "App_1");
  CHECK(refused(send(kProcess), "no new scan", ErrorCode::InvalidCommand));

  const WheelOffset moved{12, -7, 15, 6, 2, -3};
  c.setSimulatedOffset(moved);
  CHECK(send(kScan, 1, 1).state == kScan && c.phase() == P::Scanned);
  const auto before = lines.size();
  CHECK(send(kScan, 1, 1).state == kScan && lines.size() == before);     // the bit is still set: not scanned again
  CHECK(send(kNoState).state == kScan);                                  // no command: the answer stays
  t = send(kProcess);
  CHECK(t.state == kProcess && t.pose.xMm == 0);                         // first "processing", without a result
  t = send(kProcess);
  CHECK(t.state == kDone && near(t.pose, moved, 0.7, 0.4) && t.appId == 1 && t.sensorId == 1);
  const PlcTelegram wire = decode(encode(t));
  CHECK(near(wire.pose, moved, 0.8, 0.41));
  t = send(kDone);
  CHECK(t.state == kDone && near(t.pose, moved, 0.7, 0.4));              // result kept until the next command

  // next wheel of the same App: Scan again, the old result is gone
  c.setSimulatedOffset({});
  t = send(kScan);
  CHECK(t.state == kScan && t.pose.xMm == 0 && t.pose.zMm == 0);
  send(kProcess);
  CHECK(send(kDone).state == kDone);                                     // finishes first, then handles the new command
  t = send(kDone);
  CHECK(t.state == kDone && near(t.pose, {}, 0.7, 0.4));

  CHECK(refused(send(kScan | kProcess), "more than one", ErrorCode::InvalidCommand));
  // Reset stops a running process and wins over other bits
  send(kScan); send(kProcess);
  t = send(kReset | kProcess);
  CHECK(t.state == kReset && t.appId == 0 && t.pose.xMm == 0 && c.phase() == P::Idle && c.appName().empty());
  CHECK(send(kNoState).state == kReset);

  // wheel out of view -> no result, the PLC can scan again
  send(kReady); send(kPrepare, 1, 1);
  c.setSimulatedOffset({900, 0, 0, 0, 0, 0});
  send(kScan); send(kProcess);
  CHECK(refused(send(kProcess), "Process refused", ErrorCode::ProcessingFailed) && c.phase() == P::Prepared);
  c.setSimulatedOffset({});
  CHECK(send(kScan).state == kScan);

  // the sensor delivers nothing (all points out of range)
  const SensorParams normal = cam->params();
  SensorParams blind = normal;
  blind.noiseScale = 1e12;
  cam->setParams(blind);
  send(kNoState);
  CHECK(refused(send(kScan), "no data", ErrorCode::SensorGrabFailed) && c.phase() == P::Prepared);
  cam->setParams(normal);
  send(kNoState);
  t = send(kScan);
  CHECK(t.state == kScan && t.error == 0);

  // a scan without a wheel as ZeroMeasurement
  auto junk = models.add("Junk", w5).model;
  auto flat = std::make_shared<ModelCloud>();
  for (int i = 0; i < 100; ++i) flat->push_back(pcl::PointXYZ(0.001f * i, 0, 0.8f));
  models.storeCapture(junk, flat, cam->name(), cam->serialNumber());
  apps.setZeroMeasurement(app, junk->id);
  CHECK(refused(send(kPrepare, 1, 1), "ZeroMeasurement 'Junk'", ErrorCode::PrepareFailed));
  apps.setZeroMeasurement(app, model->id);
  send(kNoState);
  CHECK(send(kPrepare, 1, 1).state == kPrepare);

  // after a broken connection the PLC is told once, until its first command
  {
    WorkflowController again(apps, models, sensors);
    again.reportConnectionLost();
    PlcTelegram none, reset;
    reset.state = kReset;
    CHECK(again.step(none, "Main PLC").error == 304 && again.step(none, "Main PLC").error == 304);
    CHECK(again.step(reset, "Main PLC").error == 0);
  }

  // sensor lost after Prepare
  cam->disconnect();
  send(kNoState);
  CHECK(refused(send(kScan), "not connected", ErrorCode::SensorConnectionError));
  CHECK(!cam2->isConnected());

  std::printf("%s\n", failures ? "WORKFLOW TESTS FAILED" : "WORKFLOW TESTS PASSED");
  return failures ? 1 : 0;
}
