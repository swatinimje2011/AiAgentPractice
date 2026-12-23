// The PLC Simulator against the real application code, over TCP on this computer.
#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTcpServer>
#include <QTcpSocket>
#include <QToolButton>
#include <cmath>
#include <cstdio>
#include <functional>

#include "GUI/CommunicationDetailPage.h"
#include "GUI/WorkflowRunner.h"
#include "PlcSimulator/SimulatorWindow.h"

using namespace wm;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static bool waitFor(const std::function<bool()>& done, int ms = 6000) {
  QElapsedTimer t;
  t.start();
  while (!done()) {
    if (t.elapsed() > ms) return false;
    QApplication::processEvents(QEventLoop::AllEvents, 10);
  }
  return true;
}

int main(int argc, char** argv) {
  QApplication qt(argc, argv);

  // ---- the application side ----
  SensorManager sensors; CommInterfaceManager interfaces; ModelManager models; ApplicationManager apps;
  auto cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
  cam->connect();
  cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  auto item = interfaces.add("plc64", "PLC_1").item;
  auto model = models.add("Wheel_1", {}).model;
  cam->setWheelUnderTest({});
  models.storeCapture(model, cam->grabCloud(), cam->name(), cam->serialNumber());
  auto app = apps.add("App_1").app;
  apps.setZeroMeasurement(app, model->id);
  apps.setSensor(app, "Ensenso_1");
  apps.setInterface(app, "PLC_1");
  WorkflowRunner runner(interfaces, apps, models, sensors);
  CommunicationDetailPage page(interfaces, &runner);
  int lost = 0;
  QObject::connect(&runner, &WorkflowRunner::connectionLost, [&] { ++lost; page.updateState(); });
  runner.setSimulatedOffset(item, {15, -6, 10, 7, 0, 0});

  // ---- the simulator ----
  SimulatorWindow w;
  SimulatedPlc& plc = w.plc();
  const auto text = [&](const char* n) { return w.findChild<QLabel*>(n)->text(); };
  const auto click = [&](const char* n) { w.findChild<QPushButton*>(n)->click(); };
  quint16 port = 0;
  { QTcpServer probe; probe.listen(QHostAddress::LocalHost, 0); port = probe.serverPort(); }   // a free port

  CHECK(!item->setHost("localhost.") && !item->setHost("1.2.3") && !item->setHost("") && item->host() == "127.0.0.1");
  item->setPort(port);
  CHECK(!item->connect() && !item->isConnected() && !item->linkError().empty());               // simulator not started

  w.findChild<QSpinBox*>("port")->setValue(port);
  click("startButton");
  CHECK(plc.isRunning() && !w.findChild<QWidget*>("commands")->isEnabled());
  { SimulatedPlc second; CHECK(!second.start(port).isEmpty() && !second.isRunning()); }         // port taken
  CHECK(item->connect() && item->isConnected() && item->linkError().empty());
  CHECK(waitFor([&] { return plc.isConnected(); }) && w.findChild<QWidget*>("commands")->isEnabled());
  page.showInterface(item);
  { QTcpSocket s; s.connectToHost("127.0.0.1", port);                                           // a second application
    CHECK(waitFor([&] { return s.state() == QAbstractSocket::UnconnectedState; }) && plc.isConnected()); }

  // by hand
  const auto answer = [&] { return decode(plc.received()).state; };
  click("sendReset");
  CHECK(waitFor([&] { return answer() == kReset; }));
  click("sendScan");
  CHECK(waitFor([&] { return answer() == kNoState; }) && text("answerError") == "307 InvalidCommand");   // refused
  click("sendReady");
  CHECK(waitFor([&] { return answer() == kReady; }));

  // complete cycle
  CHECK(w.findChild<QSpinBox*>("commandDelay")->value() == 500);
  w.findChild<QSpinBox*>("commandDelay")->setValue(0);
  bool finished = false, ok = false;
  QObject::connect(&plc, &SimulatedPlc::cycleFinished, [&](bool o, const QString&) { finished = true; ok = o; });
  click("cycleButton");
  CHECK(plc.cycleRunning() && waitFor([&] { return finished; }, 15000) && ok);
  const PlcTelegram r = decode(plc.received());
  CHECK(r.state == kDone && r.appId == 1 && r.sensorId == 1);
  CHECK(std::abs(r.pose.xMm - 15) < 0.8 && std::abs(r.pose.yMm + 6) < 0.8 && std::abs(r.pose.zMm - 10) < 0.8 && std::abs(r.pose.yawDeg - 7) < 0.4);
  CHECK(text("resultX") == QString("%1 mm").arg(r.pose.xMm, 0, 'f', 1) && text("cycleResult").startsWith("Cycle OK"));

  // the same command twice = executed twice
  const auto scans = [&] { return runner.log(item).filter("Scanned: ").size(); };
  const auto before = scans();
  click("sendScan"); click("sendScan");
  CHECK(waitFor([&] { return scans() == before + 2; }));

  // bits view: toggling bits sends the commands
  const auto bit = [&](const char* n) { return w.findChild<QToolButton*>(n); };
  const auto idle = [&] { return waitFor([&] { return runner.controller(item).phase() == WorkflowController::Phase::Idle; }); };
  CHECK(w.findChild<QTabWidget*>("views")->tabText(1) == "Bits");
  bit("out_1_0")->click();                                          // Reset
  CHECK(idle() && waitFor([&] { return bit("in_1_0")->isChecked(); }));
  bit("out_1_1")->click();                                          // Ready: Reset goes off by itself
  CHECK(!bit("out_1_0")->isChecked() && decode(plc.sent()).state == kReady && waitFor([&] { return answer() == kReady; }));
  bit("out_6_1")->click();                                          // App ID 1 -> 3: there is no such App
  CHECK(decode(plc.sent()).appId == 3 && w.findChild<QSpinBox*>("appId")->value() == 3);
  bit("out_1_2")->click();
  CHECK(waitFor([&] { return answer() == kNoState; }) && runner.controller(item).lastError().find("ID 3") != std::string::npos);
  w.findChild<QSpinBox*>("appId")->setValue(1);                      // the number field changes the bits too; Prepare is still on
  CHECK(!bit("out_6_1")->isChecked() && waitFor([&] { return answer() == kPrepare; }));
  bit("out_1_3")->click();
  CHECK(waitFor([&] { return answer() == kScan; }));
  bit("out_1_3")->click();                                          // off: no command, the answer stays
  CHECK(decode(plc.sent()).state == kNoState);
  bit("out_1_4")->click();
  CHECK(waitFor([&] { return answer() == kDone; }) && bit("in_1_5")->isChecked() && bit("in_1_5")->text() == "Done\n1");
  bit("out_1_0")->click();
  CHECK(waitFor([&] { return answer() == kReset; }));
  w.findChild<QAbstractButton*>("oneState")->setChecked(false);     // free bits: a wrong telegram can be sent
  bit("out_1_0")->click();
  bit("out_1_1")->click(); bit("out_1_3")->click();
  CHECK(decode(plc.sent()).state == (kReady | kScan) && waitFor([&] { return answer() == kNoState; }));
  w.findChild<QAbstractButton*>("oneState")->setChecked(true);
  const auto frozen = plc.sent();
  plc.setBit(1, 6, true); plc.setBit(2, 0, true); plc.setBit(11, 0, true); plc.setBit(23, 0, true); plc.setBit(1, 8, true);
  CHECK(plc.sent() == frozen);                                      // unused bits and the result cannot be set

  // refused cycle, then a good one again
  finished = false; ok = true;
  w.findChild<QSpinBox*>("appId")->setValue(9);
  click("cycleButton");
  CHECK(waitFor([&] { return finished; }) && !ok && text("cycleResult").contains("refused Prepare with error 301 AppIDNotFound"));
  finished = false;
  w.findChild<QSpinBox*>("appId")->setValue(1);
  click("cycleButton");
  CHECK(waitFor([&] { return finished; }, 15000) && ok);

  // stress test: the given number of cycles, a delay between them, failures are counted
  bool stressDone = false, complete = false;
  QObject::connect(&plc, &SimulatedPlc::stressFinished, [&](bool c) { stressDone = true; complete = c; });
  const auto stress = [&](int cycles, int delay) {
    stressDone = complete = false;
    w.findChild<QSpinBox*>("stressCycles")->setValue(cycles);
    w.findChild<QSpinBox*>("stressDelay")->setValue(delay);
    click("stressButton");
  };
  const auto before5 = scans();
  const int runsBefore = runner.runsOk();
  QElapsedTimer clock;
  clock.start();
  stress(5, 200);
  CHECK(plc.stressRunning() && !w.findChild<QPushButton*>("sendReset")->isEnabled() && !w.findChild<QPushButton*>("cycleButton")->isEnabled());
  CHECK(waitFor([&] { return stressDone; }, 30000) && complete && !plc.busy());
  const StressStats good = plc.stressStats();
  CHECK(good.planned == 5 && good.passed == 5 && good.failed == 0 && scans() == before5 + 5);
  CHECK(runner.runsOk() == runsBefore + 5);                                                        // both sides count the same
  CHECK(good.minMs > 0 && good.minMs <= good.averageMs() && good.averageMs() <= good.maxMs);
  CHECK(clock.elapsed() >= good.sumMs + 4 * 190);                                                 // the delay is really there
  CHECK(text("stressResult").startsWith("OK: 5   Failed: 0") && w.findChild<QPushButton*>("sendReset")->isEnabled());
  w.findChild<QSpinBox*>("appId")->setValue(9);                                                    // every cycle fails, the test goes on
  stress(3, 0);
  CHECK(waitFor([&] { return stressDone; }) && complete && plc.stressStats().failed == 3 && plc.stressStats().passed == 0);
  CHECK(plc.stressStats().failures.size() == 1 && plc.stressStats().failures.firstKey().contains("301 AppIDNotFound"));
  w.findChild<QSpinBox*>("appId")->setValue(1);
  stress(1000, 60000);                                                                             // stopped during the delay
  CHECK(waitFor([&] { return plc.stressStats().finished() == 1; }) && plc.stressRunning() && !plc.cycleRunning());
  click("stressButton");
  CHECK(stressDone && !complete && !plc.busy() && plc.stressStats().finished() == 1);
  // delay between the commands: 5 pauses per cycle, not part of the cycle time
  w.findChild<QSpinBox*>("commandDelay")->setValue(300);
  clock.restart();
  stress(2, 0);
  CHECK(waitFor([&] { return stressDone; }, 30000) && complete && plc.stressStats().passed == 2);
  CHECK(clock.elapsed() >= plc.stressStats().sumMs + 2 * 5 * 290 && plc.stressStats().maxMs < 1500);
  finished = false;
  clock.restart();
  click("cycleButton");
  CHECK(waitFor([&] { return finished; }, 15000) && ok && clock.elapsed() >= 5 * 290);
  w.findChild<QSpinBox*>("commandDelay")->setValue(SimulatedPlc::kAnswerTimeoutMs + 1000);          // longer than the answer timeout: no error
  finished = false;
  click("cycleButton");
  waitFor([&] { return finished; }, SimulatedPlc::kAnswerTimeoutMs + 500);
  CHECK(!finished && plc.cycleRunning() && decode(plc.sent()).state == kReset);
  click("cycleButton");                                                                            // stopped during the pause
  CHECK(finished && !ok && !plc.busy());
  waitFor([] { return false; }, 700);
  CHECK(decode(plc.sent()).state == kReset);                                                       // nothing is sent afterwards
  w.findChild<QSpinBox*>("commandDelay")->setValue(0);
  finished = false;                                                                                // a single cycle still works
  click("cycleButton");
  CHECK(waitFor([&] { return finished; }, 15000) && ok && plc.stressStats().finished() == 2);

  // idle: the connection stays up without any new command
  waitFor([] { return false; }, ICommInterface::kSilenceMs + 500);
  CHECK(item->isConnected() && plc.isConnected() && lost == 0);

  // PLC stopped -> the application notices; reconnecting starts from scratch
  click("startButton");
  CHECK(waitFor([&] { return !item->isConnected(); }) && !item->linkError().empty() && waitFor([&] { return lost == 1; }));
  CHECK(item->output() == TelegramBytes{});
  click("startButton");
  CHECK(item->connect() && waitFor([&] { return plc.isConnected(); }));
  waitFor([] { return false; }, 300);
  CHECK(runner.controller(item).phase() == WorkflowController::Phase::Idle && text("answerError") == "304 ConnectionLost");
  click("sendReset");                                                                            // the first command clears it
  CHECK(waitFor([&] { return answer() == kReset; }) && text("answerError") == "0 (no error)");

  // application disconnects -> the PLC notices, also in the middle of a cycle
  finished = false; ok = true;
  click("cycleButton");
  item->disconnect();
  CHECK(waitFor([&] { return finished && !plc.isConnected(); }) && !ok && lost == 1);
  CHECK(item->connect() && waitFor([&] { return plc.isConnected(); }));                             // the same during the delay
  stress(1000, 60000);
  CHECK(waitFor([&] { return plc.stressStats().finished() == 1; }));
  item->disconnect();
  CHECK(waitFor([&] { return stressDone; }) && !complete && !plc.busy());
  // deleting a connected interface
  CHECK(item->connect() && waitFor([&] { return plc.isConnected(); }));
  interfaces.remove("PLC_1");
  CHECK(waitFor([&] { return !plc.isConnected(); }));

  // a partner that connects but never sends anything
  { QTcpServer silent; silent.listen(QHostAddress::LocalHost, 0);
    auto q = interfaces.add("kuka", "KUKA_1").item;
    q->setPort(silent.serverPort());
    CHECK(q->connect());
    CHECK(waitFor([&] { return !q->isConnected(); }, ICommInterface::kSilenceMs + 2000) && q->linkError().find("no data") != std::string::npos); }

  std::printf("%s\n", failures ? "PLC SIMULATOR TESTS FAILED" : "PLC SIMULATOR TESTS PASSED");
  return failures ? 1 : 0;
}
