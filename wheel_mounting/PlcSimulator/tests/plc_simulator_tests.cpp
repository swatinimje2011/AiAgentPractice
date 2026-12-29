// The PLC Simulator against the real application code, over TCP on this computer.
#include "../../GUI/tests/QtTest.h"

#include <QCheckBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QToolButton>
#include <cmath>
#include <memory>

#include "GUI/CommunicationDetailPage.h"
#include "GUI/MainWindow.h"
#include "GUI/PlcSimulatorProcess.h"
#include "GUI/WorkflowRunner.h"
#include "PlcSimulator/SimulatorWindow.h"

using namespace wm;

/// The data of the application: App_1 (ID 1) with Wheel_1, Ensenso_1 (ready) and PLC_1.
struct Application {
  SensorManager sensors; CommInterfaceManager interfaces; ModelManager models; ApplicationManager apps;
  std::shared_ptr<ICommInterface> item = interfaces.add("plc64", "PLC_1").item;

  Application() {
    auto cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
    cam->connect();
    cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    auto model = models.add("Wheel_1", {}).model;
    cam->setWheelUnderTest({});
    models.storeCapture(model, cam->grabCloud(), cam->name(), cam->serialNumber());
    auto app = apps.add("App_1").app;
    apps.setZeroMeasurement(app, model->id);
    apps.setSensor(app, "Ensenso_1");
    apps.setInterface(app, "PLC_1");
  }
};

/// Application and simulator, not yet connected.
class PlcSimulatorTest : public ::testing::Test, protected Application {
 protected:
  void SetUp() override {
    QObject::connect(&runner, &WorkflowRunner::connectionLost, [this] { ++lost; page.updateState(); });
    QObject::connect(&plc, &SimulatedPlc::cycleFinished, [this](bool o, const QString&) { finished = true; ok = o; });
    QObject::connect(&plc, &SimulatedPlc::stressFinished, [this](bool c) { stressDone = true; complete = c; });
    runner.setSimulatedOffset(item, {15, -6, 10, 7, 0, 0});
    { QTcpServer probe; probe.listen(QHostAddress::LocalHost, 0); port = probe.serverPort(); }   // a free port
    item->setPort(port);
    spin("port")->setValue(port);
  }

  QString text(const char* n) { return w.findChild<QLabel*>(n)->text(); }
  void click(const char* n) { w.findChild<QPushButton*>(n)->click(); }
  QSpinBox* spin(const char* n) { return w.findChild<QSpinBox*>(n); }
  std::uint8_t answer() { return decode(plc.received()).state; }
  qsizetype scans() { return runner.log(item).filter("Scanned: ").size(); }
  void stress(int cycles, int delay) {
    stressDone = complete = false;
    spin("stressCycles")->setValue(cycles);
    spin("stressDelay")->setValue(delay);
    click("stressButton");
  }

  WorkflowRunner runner{interfaces, apps, models, sensors};
  CommunicationDetailPage page{interfaces, &runner};
  int lost = 0;
  bool finished = false, ok = false;            // single cycle
  bool stressDone = false, complete = false;    // stress test
  quint16 port = 0;
  SimulatorWindow w;
  SimulatedPlc& plc = w.plc();
};

/// The same, connected and without delays between the commands.
class ConnectedPlcSimulatorTest : public PlcSimulatorTest {
 protected:
  void SetUp() override {
    PlcSimulatorTest::SetUp();
    spin("commandDelay")->setValue(0);
    click("startButton");
    ASSERT_TRUE(item->connect());
    ASSERT_TRUE(waitFor([&] { return plc.isConnected(); }));
    page.showInterface(item);
  }
};

TEST_F(PlcSimulatorTest, HostIsValidated) {
  EXPECT_FALSE(item->setHost("localhost."));
  EXPECT_FALSE(item->setHost("1.2.3"));
  EXPECT_FALSE(item->setHost(""));
  EXPECT_EQ(item->host(), "127.0.0.1");
}

TEST_F(PlcSimulatorTest, ConnectsOnlyWhenStarted) {
  // simulator not started
  EXPECT_FALSE(item->connect());
  EXPECT_FALSE(item->isConnected());
  EXPECT_FALSE(item->linkError().empty());
  click("startButton");
  EXPECT_TRUE(plc.isRunning());
  EXPECT_FALSE(w.findChild<QWidget*>("commands")->isEnabled());
  { SimulatedPlc second; EXPECT_FALSE(second.start(port).isEmpty()); EXPECT_FALSE(second.isRunning()); }         // port taken
  EXPECT_TRUE(item->connect());
  EXPECT_TRUE(item->isConnected());
  EXPECT_TRUE(item->linkError().empty());
  EXPECT_TRUE(waitFor([&] { return plc.isConnected(); }));
  EXPECT_TRUE(w.findChild<QWidget*>("commands")->isEnabled());
}

TEST_F(ConnectedPlcSimulatorTest, RefusesASecondApplication) {
  QTcpSocket s;
  s.connectToHost("127.0.0.1", port);
  EXPECT_TRUE(waitFor([&] { return s.state() == QAbstractSocket::UnconnectedState; }));
  EXPECT_TRUE(plc.isConnected());
}

TEST_F(ConnectedPlcSimulatorTest, CommandsByHand) {
  click("sendReset");
  EXPECT_TRUE(waitFor([&] { return answer() == kReset; }));
  click("sendScan");
  // refused
  EXPECT_TRUE(waitFor([&] { return answer() == kNoState; }));
  EXPECT_EQ(text("answerError"), "307 InvalidCommand");
  click("sendReady");
  EXPECT_TRUE(waitFor([&] { return answer() == kReady; }));
}

TEST_F(PlcSimulatorTest, CommandDelayIsHalfASecondAtFirst) { EXPECT_EQ(w.findChild<QSpinBox*>("commandDelay")->value(), 500); }

TEST_F(ConnectedPlcSimulatorTest, CompleteCycleGivesTheResult) {
  click("cycleButton");
  EXPECT_TRUE(plc.cycleRunning());
  EXPECT_TRUE(waitFor([&] { return finished; }, 15000));
  EXPECT_TRUE(ok);
  const PlcTelegram r = decode(plc.received());
  EXPECT_EQ(r.state, kDone);
  EXPECT_EQ(r.appId, 1);
  EXPECT_EQ(r.sensorId, 1);
  EXPECT_NEAR(r.pose.xMm, 15, 0.8);
  EXPECT_NEAR(r.pose.yMm, -6, 0.8);
  EXPECT_NEAR(r.pose.zMm, 10, 0.8);
  EXPECT_NEAR(r.pose.yawDeg, 7, 0.4);
  EXPECT_EQ(text("resultX"), QString("%1 mm").arg(r.pose.xMm, 0, 'f', 1));
  EXPECT_TRUE(text("cycleResult").startsWith("Cycle OK"));
}

TEST_F(ConnectedPlcSimulatorTest, SameCommandTwiceIsExecutedTwice) {
  click("cycleButton");                                             // prepares the App
  ASSERT_TRUE(waitFor([&] { return finished; }, 15000));
  const auto before = scans();
  click("sendScan"); click("sendScan");
  EXPECT_TRUE(waitFor([&] { return scans() == before + 2; }));
}

TEST_F(ConnectedPlcSimulatorTest, TogglingBitsSendsTheCommands) {
  const auto bit = [&](const char* n) { return w.findChild<QToolButton*>(n); };
  const auto idle = [&] { return waitFor([&] { return runner.controller(item).phase() == WorkflowController::Phase::Idle; }); };
  EXPECT_EQ(w.findChild<QTabWidget*>("views")->tabText(1), "Bits");
  bit("out_1_0")->click();                                          // Reset
  EXPECT_TRUE(idle());
  EXPECT_TRUE(waitFor([&] { return bit("in_1_0")->isChecked(); }));
  bit("out_1_1")->click();                                          // Ready: Reset goes off by itself
  EXPECT_FALSE(bit("out_1_0")->isChecked());
  EXPECT_EQ(decode(plc.sent()).state, kReady);
  EXPECT_TRUE(waitFor([&] { return answer() == kReady; }));
  bit("out_6_1")->click();                                          // App ID 1 -> 3: there is no such App
  EXPECT_EQ(decode(plc.sent()).appId, 3);
  EXPECT_EQ(w.findChild<QSpinBox*>("appId")->value(), 3);
  bit("out_1_2")->click();
  EXPECT_TRUE(waitFor([&] { return answer() == kNoState; }));
  EXPECT_NE(runner.controller(item).lastError().find("ID 3"), std::string::npos);
  w.findChild<QSpinBox*>("appId")->setValue(1);                      // the number field changes the bits too; Prepare is still on
  EXPECT_FALSE(bit("out_6_1")->isChecked());
  EXPECT_TRUE(waitFor([&] { return answer() == kPrepare; }));
  bit("out_1_3")->click();
  EXPECT_TRUE(waitFor([&] { return answer() == kScan; }));
  bit("out_1_3")->click();                                          // off: no command, the answer stays
  EXPECT_EQ(decode(plc.sent()).state, kNoState);
  bit("out_1_4")->click();
  EXPECT_TRUE(waitFor([&] { return answer() == kDone; }));
  EXPECT_TRUE(bit("in_1_5")->isChecked());
  EXPECT_EQ(bit("in_1_5")->text(), "Done\n1");
  bit("out_1_0")->click();
  EXPECT_TRUE(waitFor([&] { return answer() == kReset; }));
  w.findChild<QAbstractButton*>("oneState")->setChecked(false);     // free bits: a wrong telegram can be sent
  bit("out_1_0")->click();
  bit("out_1_1")->click(); bit("out_1_3")->click();
  EXPECT_EQ(decode(plc.sent()).state, (kReady | kScan));
  EXPECT_TRUE(waitFor([&] { return answer() == kNoState; }));
  w.findChild<QAbstractButton*>("oneState")->setChecked(true);
  const auto frozen = plc.sent();
  plc.setBit(1, 6, true); plc.setBit(2, 0, true); plc.setBit(11, 0, true); plc.setBit(23, 0, true); plc.setBit(1, 8, true);
  EXPECT_EQ(plc.sent(), frozen);                                      // unused bits and the result cannot be set
}

TEST_F(ConnectedPlcSimulatorTest, RefusedCycleThenAGoodOne) {
  ok = true;
  // refused cycle, then a good one again
  finished = false; ok = true;
  w.findChild<QSpinBox*>("appId")->setValue(9);
  click("cycleButton");
  EXPECT_TRUE(waitFor([&] { return finished; }));
  EXPECT_FALSE(ok);
  EXPECT_TRUE(text("cycleResult").contains("refused Prepare with error 301 AppIDNotFound"));
  finished = false;
  w.findChild<QSpinBox*>("appId")->setValue(1);
  click("cycleButton");
  EXPECT_TRUE(waitFor([&] { return finished; }, 15000));
  EXPECT_TRUE(ok);
}

// The given number of cycles, a delay between them, failures are counted.
TEST_F(ConnectedPlcSimulatorTest, StressTestCountsTheCycles) {
  const auto before5 = scans();
  const int runsBefore = runner.runsOk();
  QElapsedTimer clock;
  clock.start();
  stress(5, 200);
  EXPECT_TRUE(plc.stressRunning());
  EXPECT_FALSE(w.findChild<QPushButton*>("sendReset")->isEnabled());
  EXPECT_FALSE(w.findChild<QPushButton*>("cycleButton")->isEnabled());
  EXPECT_TRUE(waitFor([&] { return stressDone; }, 30000));
  EXPECT_TRUE(complete);
  EXPECT_FALSE(plc.busy());
  const StressStats good = plc.stressStats();
  EXPECT_EQ(good.planned, 5);
  EXPECT_EQ(good.passed, 5);
  EXPECT_EQ(good.failed, 0);
  EXPECT_EQ(scans(), before5 + 5);
  EXPECT_EQ(runner.runsOk(), runsBefore + 5);                                                        // both sides count the same
  EXPECT_GT(good.minMs, 0);
  EXPECT_LE(good.minMs, good.averageMs());
  EXPECT_LE(good.averageMs(), good.maxMs);
  EXPECT_GE(clock.elapsed(), good.sumMs + 4 * 190);                                                 // the delay is really there
  EXPECT_TRUE(text("stressResult").startsWith("OK: 5   Failed: 0"));
  EXPECT_TRUE(w.findChild<QPushButton*>("sendReset")->isEnabled());
}

TEST_F(ConnectedPlcSimulatorTest, StressTestGoesOnAfterFailures) {
  w.findChild<QSpinBox*>("appId")->setValue(9);                                                    // every cycle fails, the test goes on
  stress(3, 0);
  EXPECT_TRUE(waitFor([&] { return stressDone; }));
  EXPECT_TRUE(complete);
  EXPECT_EQ(plc.stressStats().failed, 3);
  EXPECT_EQ(plc.stressStats().passed, 0);
  EXPECT_EQ(plc.stressStats().failures.size(), 1);
  EXPECT_TRUE(plc.stressStats().failures.firstKey().contains("301 AppIDNotFound"));
}

TEST_F(ConnectedPlcSimulatorTest, StressTestCanBeStoppedDuringTheDelay) {
  stress(1000, 60000);                                                                             // stopped during the delay
  EXPECT_TRUE(waitFor([&] { return plc.stressStats().finished() == 1; }));
  EXPECT_TRUE(plc.stressRunning());
  EXPECT_FALSE(plc.cycleRunning());
  click("stressButton");
  EXPECT_TRUE(stressDone);
  EXPECT_FALSE(complete);
  EXPECT_FALSE(plc.busy());
  EXPECT_EQ(plc.stressStats().finished(), 1);
}

// 5 pauses per cycle, not part of the cycle time.
TEST_F(ConnectedPlcSimulatorTest, DelayBetweenTheCommands) {
  QElapsedTimer clock;
  w.findChild<QSpinBox*>("commandDelay")->setValue(300);
  clock.restart();
  stress(2, 0);
  EXPECT_TRUE(waitFor([&] { return stressDone; }, 30000));
  EXPECT_TRUE(complete);
  EXPECT_EQ(plc.stressStats().passed, 2);
  EXPECT_GE(clock.elapsed(), plc.stressStats().sumMs + 2 * 5 * 290);
  EXPECT_LT(plc.stressStats().maxMs, 1500);
  finished = false;
  clock.restart();
  click("cycleButton");
  EXPECT_TRUE(waitFor([&] { return finished; }, 15000));
  EXPECT_TRUE(ok);
  EXPECT_GE(clock.elapsed(), 5 * 290);
}

TEST_F(ConnectedPlcSimulatorTest, LongCommandDelayIsNoErrorAndCanBeStopped) {
  w.findChild<QSpinBox*>("commandDelay")->setValue(SimulatedPlc::kAnswerTimeoutMs + 1000);          // longer than the answer timeout: no error
  finished = false;
  click("cycleButton");
  waitFor([&] { return finished; }, SimulatedPlc::kAnswerTimeoutMs + 500);
  EXPECT_FALSE(finished);
  EXPECT_TRUE(plc.cycleRunning());
  EXPECT_EQ(decode(plc.sent()).state, kReset);
  click("cycleButton");                                                                            // stopped during the pause
  EXPECT_TRUE(finished);
  EXPECT_FALSE(ok);
  EXPECT_FALSE(plc.busy());
  waitFor([] { return false; }, 700);
  EXPECT_EQ(decode(plc.sent()).state, kReset);                                                       // nothing is sent afterwards
  spin("commandDelay")->setValue(0);
  finished = false;                                                                                // a single cycle still works
  click("cycleButton");
  EXPECT_TRUE(waitFor([&] { return finished; }, 15000));
  EXPECT_TRUE(ok);
}

TEST_F(ConnectedPlcSimulatorTest, SingleCycleKeepsTheStressStatistics) {
  stress(2, 0);
  ASSERT_TRUE(waitFor([&] { return stressDone; }, 30000));
  click("cycleButton");
  EXPECT_TRUE(waitFor([&] { return finished; }, 15000));
  EXPECT_TRUE(ok);
  EXPECT_EQ(plc.stressStats().finished(), 2);
}

TEST_F(ConnectedPlcSimulatorTest, ConnectionStaysUpWithoutNewCommands) {
  // idle: the connection stays up without any new command
  waitFor([] { return false; }, ICommInterface::kSilenceMs + 500);
  EXPECT_TRUE(item->isConnected());
  EXPECT_TRUE(plc.isConnected());
  EXPECT_EQ(lost, 0);
}

TEST_F(ConnectedPlcSimulatorTest, StoppedPlcIsNoticedAndReconnectingStartsFromScratch) {
  // PLC stopped -> the application notices; reconnecting starts from scratch
  click("startButton");
  EXPECT_TRUE(waitFor([&] { return !item->isConnected(); }));
  EXPECT_FALSE(item->linkError().empty());
  EXPECT_TRUE(waitFor([&] { return lost == 1; }));
  EXPECT_EQ(item->output(), TelegramBytes{});
  click("startButton");
  EXPECT_TRUE(item->connect());
  EXPECT_TRUE(waitFor([&] { return plc.isConnected(); }));
  waitFor([] { return false; }, 300);
  EXPECT_EQ(runner.controller(item).phase(), WorkflowController::Phase::Idle);
  EXPECT_EQ(text("answerError"), "304 ConnectionLost");
  click("sendReset");                                                                            // the first command clears it
  EXPECT_TRUE(waitFor([&] { return answer() == kReset; }));
  EXPECT_EQ(text("answerError"), "0 (no error)");
}

TEST_F(ConnectedPlcSimulatorTest, DisconnectDuringACycle) {
  ok = true;
  click("cycleButton");
  item->disconnect();
  EXPECT_TRUE(waitFor([&] { return finished && !plc.isConnected(); }));
  EXPECT_FALSE(ok);
  EXPECT_EQ(lost, 0);
}

TEST_F(ConnectedPlcSimulatorTest, DisconnectDuringTheStressTestDelay) {
  stress(1000, 60000);
  EXPECT_TRUE(waitFor([&] { return plc.stressStats().finished() == 1; }));
  item->disconnect();
  EXPECT_TRUE(waitFor([&] { return stressDone; }));
  EXPECT_FALSE(complete);
  EXPECT_FALSE(plc.busy());
}

TEST_F(ConnectedPlcSimulatorTest, DeletingTheInterfaceDisconnects) {
  interfaces.remove("PLC_1");
  EXPECT_TRUE(waitFor([&] { return !plc.isConnected(); }));
}

TEST_F(PlcSimulatorTest, PartnerThatNeverSendsAnythingIsDropped) {
  QTcpServer silent;
  silent.listen(QHostAddress::LocalHost, 0);
  auto q = interfaces.add("kuka", "KUKA_1").item;
  q->setPort(silent.serverPort());
  EXPECT_TRUE(q->connect());
  EXPECT_TRUE(waitFor([&] { return !q->isConnected(); }, ICommInterface::kSilenceMs + 2000));
  EXPECT_NE(q->linkError().find("no data"), std::string::npos);
}

// ---- Option "Start with PLC Simulator": the application runs the real program ----

/// Programs started by this test that are running now.
static int runningSimulators() {
  QProcess ps;
  ps.start("pgrep", {"-c", "-P", QString::number(QCoreApplication::applicationPid()), "-f", PLC_SIMULATOR_PROGRAM});
  ps.waitForFinished();
  return ps.readAllStandardOutput().trimmed().toInt();
}

TEST(StartWithPlcSimulator, OpensAndClosesWithTheOptionAndTheApplication) {
  QTemporaryDir dir;
  const QString cfg = dir.filePath("Config");
  auto w = std::make_unique<MainWindow>(cfg, PLC_SIMULATOR_PROGRAM);
  const auto option = [&] { return w->findChild<QCheckBox*>("startWithPlcSimulator"); };
  const auto running = [&] { return w->findChild<PlcSimulatorProcess*>()->isRunning(); };
  const auto status = [&] { return w->findChild<QLabel*>("plcSimulatorStatus")->text(); };
  EXPECT_FALSE(running());
  EXPECT_EQ(runningSimulators(), 0);

  option()->click();   // on: opens now
  EXPECT_TRUE(waitFor([&] { return runningSimulators() == 1; }));
  EXPECT_EQ(status(), "The PLC Simulator is running.");
  option()->click();   // off: closes now
  EXPECT_FALSE(running());
  EXPECT_EQ(runningSimulators(), 0);
  EXPECT_EQ(status(), "The PLC Simulator is not running.");

  option()->click();
  EXPECT_TRUE(waitFor([&] { return runningSimulators() == 1; }));
  w.reset();           // the application is closed
  EXPECT_EQ(runningSimulators(), 0);

  w = std::make_unique<MainWindow>(cfg, PLC_SIMULATOR_PROGRAM);   // next start: opens by itself
  EXPECT_TRUE(option()->isChecked());
  EXPECT_TRUE(waitFor([&] { return runningSimulators() == 1; }));

  option()->click();
  w = std::make_unique<MainWindow>(cfg, PLC_SIMULATOR_PROGRAM);   // switched off: stays closed
  EXPECT_FALSE(option()->isChecked());
  EXPECT_FALSE(running());
}
