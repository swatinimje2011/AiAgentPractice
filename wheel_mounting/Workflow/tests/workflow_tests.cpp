#include <gtest/gtest.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <string>
#include <thread>
#include <vector>

#include "Workflow/WorkflowController.h"

using namespace wm;

static ::testing::AssertionResult near(const PoseDiff& d, const WheelOffset& o, double mm, double deg) {
  if (std::abs(d.xMm - o.xMm) < mm && std::abs(d.yMm - o.yMm) < mm && std::abs(d.zMm - o.zMm) < mm &&
      std::abs(d.yawDeg - o.yawDeg) < deg && std::abs(d.pitchDeg - o.pitchDeg) < deg && std::abs(d.rollDeg - o.rollDeg) < deg)
    return ::testing::AssertionSuccess();
  return ::testing::AssertionFailure() << "X/Y/Z [mm], Yaw/Pitch/Roll [deg]\n  got  " << d.xMm << " " << d.yMm << " " << d.zMm << ", "
                                       << d.yawDeg << " " << d.pitchDeg << " " << d.rollDeg << "\n  want " << o.xMm << " " << o.yMm << " "
                                       << o.zMm << ", " << o.yawDeg << " " << o.pitchDeg << " " << o.rollDeg;
}

// ---- measuring ----

/// A connected simulated sensor.
struct Camera {
  SensorManager sensors;
  std::shared_ptr<ISensor> cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
  Camera() { cam->connect(); }
};

/// Known displacements of the simulated wheel come back, for different wheels.
class MeasureWheelTest : public ::testing::TestWithParam<WheelData>, protected Camera {};

TEST_P(MeasureWheelTest, KnownDisplacementsComeBack) {
  const WheelData w = GetParam();
  EXPECT_TRUE(validate(w).empty());
  cam->setWheelUnderTest({w.rimDiameterInch, w.boltCount, w.boltCirclePcdMm, w.boltHoleDiameterMm, w.centreBoreMm});
  const WheelPose ref = measureWheel(*cam->grabCloud(), w);
  ASSERT_TRUE(ref.ok()) << ref.error;
  for (const WheelOffset& o : std::vector<WheelOffset>{{}, {10, -5, 20, 0, 0, 0}, {0, 0, 0, 12, 0, 0}, {-15, 8, -30, -8, 3, -4}, {25, 25, 40, 5, -5, 5}}) {
    cam->setWheelOffset(o);
    const WheelPose p = measureWheel(*cam->grabCloud(), w);
    ASSERT_TRUE(p.ok()) << p.error;
    EXPECT_TRUE(near(poseDifference(ref, p), o, 0.7, 0.4));
  }
}

INSTANTIATE_TEST_SUITE_P(Wheels, MeasureWheelTest,
                         ::testing::Values(WheelData{}, WheelData{15, 6, 4, 100, 14, 56.1, 40}, WheelData{20, 9, 6, 139.7, 14, 106.1, 20},
                                           WheelData{24, 14, 8, 170, 20, 125, 0}, WheelData{16, 6, 3, 98, 15, 58.1, 30}),
                         [](const auto& info) {
                           return "Rim" + std::to_string(static_cast<int>(info.param.rimDiameterInch)) + "Bolts" + std::to_string(info.param.boltCount);
                         });

class MeasureStandardWheelTest : public ::testing::Test, protected Camera {
 protected:
  void SetUp() override {
    cam->setWheelUnderTest({});
    refCloud = cam->grabCloud();
    ASSERT_TRUE(refCloud);
  }
  const WheelData w5;   // 5 x 112
  CloudPtr refCloud;
};

TEST_F(MeasureStandardWheelTest, TurnBeyondHalfAHoleSpacingIsAmbiguous) {
  const WheelPose ref = measureWheel(*refCloud, w5);
  cam->setWheelOffset({0, 0, 0, 70, 0, 0});   // 5 equal holes: a turn of 70 looks like one of -2 degrees
  EXPECT_TRUE(near(poseDifference(ref, measureWheel(*cam->grabCloud(), w5)), {0, 0, 0, -2, 0, 0}, 0.7, 0.4));
}

TEST_F(MeasureStandardWheelTest, RefusesAnotherWheelAndAnEmptyCloud) {
  WheelData w4 = w5; w4.boltCount = 4;
  EXPECT_FALSE(measureWheel(*refCloud, w4).ok());                             // another wheel than expected
  EXPECT_FALSE(measureWheel({}, w5).ok());
}

// ---- the state machine ----

/// App_1 (ID 1) = Wheel_1 + Ensenso_1 (ID 1, connected and calibrated) + "Main PLC"; Ensenso_2 (ID 2) is not connected.
class WorkflowControllerTest : public ::testing::Test, protected Camera {
 protected:
  using P = WorkflowController::Phase;

  void SetUp() override {
    cam2 = sensors.add("sim_ensenso", "Ensenso_2").sensor;
    cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    cam->setWheelUnderTest({});
    model = models.add("Wheel_1", w5).model;
    ASSERT_TRUE(models.storeCapture(model, cam->grabCloud(), cam->name(), cam->serialNumber()).empty());
    app = apps.add("App_1").app;
    apps.setZeroMeasurement(app, model->id);
    apps.setSensor(app, "ensenso_1");
    apps.setInterface(app, "Main PLC");
    c.onLog = [this](const std::string& s) { lines.push_back(s); };
  }

  PlcTelegram send(std::uint8_t state, int appId = 0, int sensorId = 0, const char* from = "Main PLC") {
    PlcTelegram t;
    t.state = state; t.appId = static_cast<std::uint16_t>(appId); t.sensorId = static_cast<std::uint16_t>(sensorId);
    return c.step(t, from);
  }
  void prepare() {
    send(kReset);
    send(kReady);
    ASSERT_EQ(send(kPrepare, 1, 1).state, kPrepare);
  }
  ::testing::AssertionResult refused(const PlcTelegram& t, const char* why, ErrorCode code) {
    if (t.state == kNoState && t.error == static_cast<std::uint16_t>(code) && c.lastError().find(why) != std::string::npos)
      return ::testing::AssertionSuccess();
    return ::testing::AssertionFailure() << "state " << int(t.state) << ", error " << t.error << ", text: " << c.lastError();
  }

  const WheelData w5;   // 5 x 112
  std::shared_ptr<ISensor> cam2;
  ModelManager models;
  ApplicationManager apps;
  decltype(models.find("")) model;
  decltype(apps.find("")) app;
  WorkflowController c{apps, models, sensors};
  std::vector<std::string> lines;
  PlcTelegram t;
};

TEST_F(WorkflowControllerTest, NothingHappensWithoutACommand) {
  EXPECT_EQ(send(kNoState).state, kNoState);
  EXPECT_EQ(c.phase(), P::Idle);
  EXPECT_TRUE(lines.empty());
}

TEST_F(WorkflowControllerTest, CommandsInTheWrongOrderAreRefused) {
  EXPECT_TRUE(refused(send(kPrepare, 1, 1), "send Ready first", ErrorCode::InvalidCommand));
  EXPECT_TRUE(refused(send(kScan), "no App is prepared", ErrorCode::InvalidCommand));
  EXPECT_TRUE(refused(send(kDone), "no result", ErrorCode::InvalidCommand));
  t = send(kReset);
  // an accepted command clears the error
  EXPECT_EQ(t.state, kReset);
  EXPECT_EQ(t.error, 0);
  EXPECT_TRUE(c.lastError().empty());
  EXPECT_EQ(send(kReady).state, kReady);
  EXPECT_EQ(c.phase(), P::Ready);
}

TEST_F(WorkflowControllerTest, PrepareReportsWhatIsMissing) {
  cam->setCalibrationJson("");
  send(kReady);
  EXPECT_TRUE(refused(send(kPrepare, 9, 1), "no App with ID 9", ErrorCode::AppIDNotFound));
  EXPECT_TRUE(refused(send(kPrepare, 1, 9), "no sensor with ID 9", ErrorCode::SensorIDNotFound));        // IDs changed while the bit stayed set
  EXPECT_TRUE(refused(send(kPrepare, 1, 2), "uses sensor", ErrorCode::PrepareFailed));
  EXPECT_TRUE(refused(send(kPrepare, 1, 1), "not fully calibrated", ErrorCode::SensorIsNotCalibrated));
  EXPECT_TRUE(c.appName().empty());
  cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  send(kNoState);
  EXPECT_TRUE(refused(send(kPrepare, 1, 1, "KUKA_1"), "belongs to interface", ErrorCode::PrepareFailed));
  send(kNoState);
  apps.setZeroMeasurement(app, "");
  EXPECT_TRUE(refused(send(kPrepare, 1, 1), "no ZeroMeasurement", ErrorCode::ZeroMeasurementNotPresent));
  apps.setZeroMeasurement(app, model->id);
  send(kNoState);
  t = send(kPrepare, 1, 1);
  EXPECT_EQ(t.state, kPrepare);
  EXPECT_EQ(t.appId, 1);
  EXPECT_EQ(t.sensorId, 1);
  EXPECT_EQ(c.appName(), "App_1");
  EXPECT_TRUE(refused(send(kProcess), "no new scan", ErrorCode::InvalidCommand));
}

TEST_F(WorkflowControllerTest, CompleteRunMeasuresTheOffset) {
  ASSERT_NO_FATAL_FAILURE(prepare());
  const WheelOffset moved{12, -7, 15, 6, 2, -3};
  c.setSimulatedOffset(moved);
  EXPECT_EQ(send(kScan, 1, 1).state, kScan);
  EXPECT_EQ(c.phase(), P::Scanned);
  const auto before = lines.size();
  // the bit is still set: not scanned again
  EXPECT_EQ(send(kScan, 1, 1).state, kScan);
  EXPECT_EQ(lines.size(), before);
  EXPECT_EQ(send(kNoState).state, kScan);                                  // no command: the answer stays
  t = send(kProcess);
  // first "processing", without a result
  EXPECT_EQ(t.state, kProcess);
  EXPECT_EQ(t.pose.xMm, 0);
  t = send(kProcess);
  EXPECT_EQ(t.state, kDone);
  EXPECT_TRUE(near(t.pose, moved, 0.7, 0.4));
  EXPECT_EQ(t.appId, 1);
  EXPECT_EQ(t.sensorId, 1);
  const PlcTelegram wire = decode(encode(t));
  EXPECT_TRUE(near(wire.pose, moved, 0.8, 0.41));
  t = send(kDone);
  // result kept until the next command
  EXPECT_EQ(t.state, kDone);
  EXPECT_TRUE(near(t.pose, moved, 0.7, 0.4));
}

TEST_F(WorkflowControllerTest, NextWheelOfTheSameAppNeedsOnlyScan) {
  ASSERT_NO_FATAL_FAILURE(prepare());
  c.setSimulatedOffset({12, -7, 15, 6, 2, -3});
  send(kScan); send(kProcess);
  ASSERT_EQ(send(kProcess).state, kDone);
  c.setSimulatedOffset({});
  t = send(kScan);
  EXPECT_EQ(t.state, kScan);
  EXPECT_EQ(t.pose.xMm, 0);
  EXPECT_EQ(t.pose.zMm, 0);
  send(kProcess);
  EXPECT_EQ(send(kDone).state, kDone);                                     // finishes first, then handles the new command
  t = send(kDone);
  EXPECT_EQ(t.state, kDone);
  EXPECT_TRUE(near(t.pose, {}, 0.7, 0.4));
}

TEST_F(WorkflowControllerTest, MoreThanOneStateBitIsRefused) {
  EXPECT_TRUE(refused(send(kScan | kProcess), "more than one", ErrorCode::InvalidCommand));
}

TEST_F(WorkflowControllerTest, ResetStopsARunningProcessAndWinsOverOtherBits) {
  ASSERT_NO_FATAL_FAILURE(prepare());
  send(kScan); send(kProcess);
  t = send(kReset | kProcess);
  EXPECT_EQ(t.state, kReset);
  EXPECT_EQ(t.appId, 0);
  EXPECT_EQ(t.pose.xMm, 0);
  EXPECT_EQ(c.phase(), P::Idle);
  EXPECT_TRUE(c.appName().empty());
  EXPECT_EQ(send(kNoState).state, kReset);
}

TEST_F(WorkflowControllerTest, WheelOutOfViewGivesNoResultAndCanBeScannedAgain) {
  ASSERT_NO_FATAL_FAILURE(prepare());
  c.setSimulatedOffset({900, 0, 0, 0, 0, 0});
  send(kScan); send(kProcess);
  EXPECT_TRUE(refused(send(kProcess), "Process refused", ErrorCode::ProcessingFailed));
  EXPECT_EQ(c.phase(), P::Prepared);
  c.setSimulatedOffset({});
  EXPECT_EQ(send(kScan).state, kScan);
}

TEST_F(WorkflowControllerTest, SensorWithoutDataIsReported) {   // all points out of range
  ASSERT_NO_FATAL_FAILURE(prepare());
  const SensorParams normal = cam->params();
  SensorParams blind = normal;
  blind.noiseScale = 1e12;
  cam->setParams(blind);
  send(kNoState);
  EXPECT_TRUE(refused(send(kScan), "no data", ErrorCode::SensorGrabFailed));
  EXPECT_EQ(c.phase(), P::Prepared);
  cam->setParams(normal);
  send(kNoState);
  t = send(kScan);
  EXPECT_EQ(t.state, kScan);
  EXPECT_EQ(t.error, 0);
}

TEST_F(WorkflowControllerTest, ZeroMeasurementWithoutAWheelIsRefused) {
  send(kReady);
  auto junk = models.add("Junk", w5).model;
  auto flat = std::make_shared<ModelCloud>();
  for (int i = 0; i < 100; ++i) flat->push_back(pcl::PointXYZ(0.001f * i, 0, 0.8f));
  models.storeCapture(junk, flat, cam->name(), cam->serialNumber());
  apps.setZeroMeasurement(app, junk->id);
  EXPECT_TRUE(refused(send(kPrepare, 1, 1), "ZeroMeasurement 'Junk'", ErrorCode::PrepareFailed));
  apps.setZeroMeasurement(app, model->id);
  send(kNoState);
  EXPECT_EQ(send(kPrepare, 1, 1).state, kPrepare);
}

TEST_F(WorkflowControllerTest, SensorLostAfterPrepare) {
  ASSERT_NO_FATAL_FAILURE(prepare());
  cam->disconnect();
  send(kNoState);
  EXPECT_TRUE(refused(send(kScan), "not connected", ErrorCode::SensorConnectionError));
  EXPECT_FALSE(cam2->isConnected());
}

// After a broken connection the PLC is told once, until its first command.
TEST_F(WorkflowControllerTest, ConnectionLostIsReportedUntilTheFirstCommand) {
  WorkflowController again(apps, models, sensors);
  again.reportConnectionLost();
  PlcTelegram none, reset;
  reset.state = kReset;
  EXPECT_EQ(again.step(none, "Main PLC").error, 304);
  EXPECT_EQ(again.step(none, "Main PLC").error, 304);
  EXPECT_EQ(again.step(reset, "Main PLC").error, 0);
}

// One RunResult per run; the cycle time starts with Reset (or the first command after the last result).
TEST_F(WorkflowControllerTest, OneRunResultPerRun) {
  WorkflowController r(apps, models, sensors);
  std::vector<RunResult> runs;
  r.onRun = [&](const RunResult& x) { runs.push_back(x); };
  const auto cmd = [&](std::uint8_t state, std::uint16_t appId = 1) {
    PlcTelegram x;
    x.state = state; x.appId = appId; x.sensorId = 1;
    r.step(x, "Main PLC");
  };
  const auto pause = [] { std::this_thread::sleep_for(std::chrono::milliseconds(1000)); };   // far longer than a run
  cmd(kScan);                                                          // wrong order: no run
  cmd(kReset); pause(); cmd(kReady); cmd(kPrepare); cmd(kScan); cmd(kProcess); cmd(kProcess);
  ASSERT_EQ(runs.size(), 1);
  EXPECT_TRUE(runs[0].ok());
  EXPECT_EQ(runs[0].appId, 1);
  EXPECT_EQ(runs[0].sensorId, 1);
  EXPECT_GE(runs[0].cycleMs, 1000);
  EXPECT_TRUE(near(runs[0].pose, {}, 0.7, 0.4));
  cmd(kDone); pause();                                                 // waiting for the next wheel does not count
  cmd(kScan); cmd(kProcess); cmd(kProcess);
  ASSERT_EQ(runs.size(), 2);
  EXPECT_TRUE(runs[1].ok());
  EXPECT_LT(runs[1].cycleMs, 1000);
  pause();
  cmd(kReady); cmd(kPrepare, 9);
  ASSERT_EQ(runs.size(), 3);
  EXPECT_EQ(runs[2].error, ErrorCode::AppIDNotFound);
  EXPECT_EQ(runs[2].appId, 9);
  EXPECT_EQ(runs[2].sensorId, 1);
  EXPECT_LT(runs[2].cycleMs, 1000);
  cmd(kReady); cmd(kPrepare); cmd(kScan); cmd(kReset);                 // interrupted: no result
  EXPECT_EQ(runs.size(), 3);
}
