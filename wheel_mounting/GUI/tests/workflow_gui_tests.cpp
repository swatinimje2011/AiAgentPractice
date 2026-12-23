// GUI tests of the PLC workflow: a PLC on this computer sends commands, the "Workflow" tab shows what happens.
#include <QApplication>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <cmath>
#include <cstdio>
#include <functional>

#include "../../Communication/tests/FakePlc.h"
#include "GUI/CommunicationDetailPage.h"
#include "GUI/LiveViewTab.h"
#include "GUI/WorkflowRunner.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL (workflow) line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int workflowGuiTests() {
  using namespace wm;
  SensorManager sensors;
  CommInterfaceManager interfaces;
  ModelManager models;
  ApplicationManager apps;
  auto cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
  cam->connect();
  cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  auto plc = interfaces.add("plc64", "PLC_1").item;
  auto model = models.add("Wheel_1", {}).model;
  cam->setWheelUnderTest({});
  models.storeCapture(model, cam->grabCloud(), cam->name(), cam->serialNumber());
  auto app = apps.add("App_1").app;
  apps.changeId(app, "300");   // needs both ID bytes
  apps.setZeroMeasurement(app, model->id);
  apps.setSensor(app, "Ensenso_1");
  apps.setInterface(app, "PLC_1");

  WorkflowRunner runner(interfaces, apps, models, sensors);
  CommunicationDetailPage page(interfaces, &runner);
  QObject::connect(&page, &CommunicationDetailPage::connectionChanged, &runner, &WorkflowRunner::poll);
  page.showInterface(plc);
  const auto text = [&](const char* name) { return page.findChild<QLabel*>(name)->text(); };
  const auto click = [&](const char* name) { page.findChild<QPushButton*>(name)->click(); };
  const auto waitFor = [](const std::function<bool()>& done) {
    QElapsedTimer t;
    t.start();
    while (!done() && t.elapsed() < 6000) QApplication::processEvents(QEventLoop::AllEvents, 10);
    return done();
  };
  auto fake = std::make_unique<FakePlc>();
  const auto send = [&](std::uint8_t state) {
    PlcTelegram c;
    c.state = state; c.appId = 300; c.sensorId = 1;
    fake->send(encode(c));
  };
  const auto answer = [&] { return decode(fake->received()).state; };

  LiveViewTab live(sensors, interfaces, runner);   // follows the workflow by itself
  const auto liveText = [&](const char* name) { auto* l = live.findChild<QLabel*>(name); return l ? l->text() : QString(); };
  const auto liveBit = [&](const char* name) { auto* l = live.findChild<QLabel*>(name); return l && l->property("active").toBool(); };
  CHECK(liveText("connectedInterfaces").contains("No communication interface") && liveText("liveState").isEmpty());
  CHECK(liveText("runCounter") == "0");

  auto* tabs = page.findChild<QTabWidget*>();
  CHECK(tabs->count() == 2 && tabs->tabText(1) == "Workflow");
  CHECK(text("workflowState").contains("Not connected"));
  plc->setPort(fake->port());
  click("toggleConnectionButton");
  CHECK(plc->isConnected() && !text("workflowState").contains("Not connected"));

  CHECK(liveText("connectedInterfaces").contains("PLC_1") && liveText("liveState").startsWith("PLC_1: Reset"));

  send(kPrepare);
  CHECK(waitFor([&] { return text("workflowError").contains("send Ready first"); }) && text("workflowError").startsWith("Error 307 InvalidCommand"));
  CHECK(liveText("liveError").startsWith("Error 307 InvalidCommand"));
  send(kReset);
  CHECK(waitFor([&] { return answer() == kReset; }) && text("workflowError").isEmpty());
  send(kReady);
  CHECK(waitFor([&] { return answer() == kReady; }));
  send(kPrepare);
  CHECK(waitFor([&] { return answer() == kPrepare; }) && text("workflowState").contains("App_1") && text("inIds") == "300 / 1");
  CHECK(text("inBytes").startsWith("04 00 00 00 01 2C 00 01") && text("outBytes").startsWith("04 00 00 00 01 2C 00 01"));
  page.findChild<QDoubleSpinBox*>("offsetX")->setValue(20);
  page.findChild<QDoubleSpinBox*>("offsetYaw")->setValue(5);
  CHECK(liveBit("livePrepare") && !liveBit("liveScan") && liveText("liveError").isEmpty() && liveText("scanTitle") == "No scan yet");
  send(kScan);
  CHECK(waitFor([&] { return answer() == kScan; }) && text("resultX") == "-");
  CHECK(liveBit("liveScan") && liveText("scanTitle").startsWith("Scan of App 'App_1' (PLC_1)"));   // only now
  send(kProcess);
  CHECK(waitFor([&] { return answer() == kDone; }));
  const PlcTelegram done = decode(fake->received());
  CHECK(std::abs(done.pose.xMm - 20) < 0.8 && std::abs(done.pose.yawDeg - 5) < 0.4);
  CHECK(text("resultX") == QString("%1 mm").arg(done.pose.xMm, 0, 'f', 1));
  CHECK(page.findChild<QPlainTextEdit*>("workflowLog")->toPlainText().contains("Done: X "));

  CHECK(liveBit("liveDone") && liveText("liveResult").startsWith("X ") && liveText("scanTitle").startsWith("Scan of"));
  CHECK(liveText("runCounter") == "1" && runner.runsOk() == 1 && runner.runsFailed() == 0);   // the refused command was no run
  send(kReset);                           // the next job starts without the old scan
  CHECK(waitFor([&] { return answer() == kReset; }) && liveText("scanTitle") == "No scan yet" && liveText("liveResult").isEmpty());

  send(kNoState);
  click("toggleConnectionButton");        // disconnecting ends the job
  CHECK(!plc->isConnected() && plc->output() == TelegramBytes{} && text("workflowState").contains("Not connected"));
  click("toggleConnectionButton");
  send(kScan);
  CHECK(waitFor([&] { return text("workflowError").contains("no App is prepared"); }));
  CHECK(page.findChild<QDoubleSpinBox*>("offsetX")->value() == 20 && runner.simulatedOffset(plc).xMm == 20);

  CHECK(liveText("runCounter") == "1");    // survives a disconnect
  send(kReady);
  CHECK(waitFor([&] { return answer() == kReady; }));
  cam->disconnect();
  send(kPrepare);                         // fails: sensor not connected
  CHECK(waitFor([&] { return liveText("runCounter") == "2"; }) && runner.runsFailed() == 1 && liveText("runDetail").contains("Failed: 1"));
  { WorkflowRunner restarted(interfaces, apps, models, sensors); CHECK(restarted.runsOk() + restarted.runsFailed() == 0); }

  fake.reset();                           // the PLC is switched off
  CHECK(waitFor([&] { return !plc->isConnected(); }) && !plc->linkError().empty());
  CHECK(waitFor([&] { return text("workflowError").startsWith("Error 304 ConnectionLost"); }));
  CHECK(liveText("liveState") == "PLC_1: Not connected" && liveText("liveError").startsWith("Error 304 ConnectionLost"));
  interfaces.remove("PLC_1");             // a deleted interface is no longer served
  runner.poll();
  std::printf("%s\n", failures ? "workflow GUI checks failed" : "workflow GUI checks passed");
  return failures;
}
