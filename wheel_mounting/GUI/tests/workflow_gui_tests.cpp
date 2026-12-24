// GUI tests of the PLC workflow: a PLC on this computer sends commands; the "Workflow" tab, Live View and Result page follow.
#include "QtTest.h"

#include <QDateTime>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableView>
#include <cmath>
#include <memory>

#include "../../Communication/tests/FakePlc.h"
#include "GUI/CommunicationDetailPage.h"
#include "GUI/LiveViewTab.h"
#include "GUI/ResultTab.h"
#include "GUI/WorkflowRunner.h"

using namespace wm;

/// App_1 (ID 300: needs both ID bytes) with Wheel_1, Ensenso_1 (ready) and PLC_1.
struct WorkflowData {
  SensorManager sensors;
  CommInterfaceManager interfaces;
  ModelManager models;
  ApplicationManager apps;
  std::shared_ptr<ISensor> cam = sensors.add("sim_ensenso", "Ensenso_1").sensor;
  std::shared_ptr<ICommInterface> plc = interfaces.add("plc64", "PLC_1").item;

  WorkflowData() {
    cam->connect();
    cam->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    auto model = models.add("Wheel_1", {}).model;
    cam->setWheelUnderTest({});
    models.storeCapture(model, cam->grabCloud(), cam->name(), cam->serialNumber());
    auto app = apps.add("App_1").app;
    apps.changeId(app, "300");
    apps.setZeroMeasurement(app, model->id);
    apps.setSensor(app, "Ensenso_1");
    apps.setInterface(app, "PLC_1");
  }
};

class WorkflowGuiTest : public ::testing::Test, protected WorkflowData {
 protected:
  void SetUp() override {
    QObject::connect(&page, &CommunicationDetailPage::connectionChanged, &runner, &WorkflowRunner::poll);
    page.showInterface(plc);
    plc->setPort(fake->port());
  }
  void connectPlc() {
    click("toggleConnectionButton");
    ASSERT_TRUE(plc->isConnected());
  }
  void prepare() {
    for (const auto state : {kReset, kReady, kPrepare}) {
      send(state);
      ASSERT_TRUE(waitFor([&] { return answer() == state; }));
    }
  }
  void scanAndProcess() {
    send(kScan);
    ASSERT_TRUE(waitFor([&] { return answer() == kScan; }));
    send(kProcess);
    ASSERT_TRUE(waitFor([&] { return answer() == kDone; }));
  }

  void send(std::uint8_t state) {
    PlcTelegram c;
    c.state = state; c.appId = 300; c.sensorId = 1;
    fake->send(encode(c));
  }
  std::uint8_t answer() { return decode(fake->received()).state; }
  void click(const char* name) { page.findChild<QPushButton*>(name)->click(); }
  QString text(const char* name) { return page.findChild<QLabel*>(name)->text(); }
  QString liveText(const char* name) { auto* l = live.findChild<QLabel*>(name); return l ? l->text() : QString(); }
  bool liveBit(const char* name) { auto* l = live.findChild<QLabel*>(name); return l && l->property("active").toBool(); }
  QString cell(int row, int col) { return table->index(row, col).data().toString(); }

  WorkflowRunner runner{interfaces, apps, models, sensors};
  CommunicationDetailPage page{interfaces, &runner};
  std::unique_ptr<FakePlc> fake = std::make_unique<FakePlc>();
  LiveViewTab live{sensors, interfaces, runner};   // follows the workflow by itself
  ResultTab results{runner};
  QAbstractItemModel* table = results.findChild<QTableView*>("resultTable")->model();
};

TEST_F(WorkflowGuiTest, StartsDisconnectedAndEmpty) {
  EXPECT_TRUE(liveText("connectedInterfaces").contains("No communication interface"));
  EXPECT_TRUE(liveText("liveState").isEmpty());
  EXPECT_EQ(liveText("runCounter"), "0");
  EXPECT_EQ(table->rowCount(), 0);
  EXPECT_EQ(table->columnCount(), 12);
  EXPECT_EQ(table->headerData(0, Qt::Horizontal).toString(), "Run\nCounter");
  EXPECT_EQ(table->headerData(1, Qt::Horizontal).toString(), "Date and\nTime of Day");

  auto* tabs = page.findChild<QTabWidget*>();
  EXPECT_EQ(tabs->count(), 2);
  EXPECT_EQ(tabs->tabText(1), "Workflow");
  EXPECT_TRUE(text("workflowState").contains("Not connected"));
}

TEST_F(WorkflowGuiTest, ConnectingIsShown) {
  click("toggleConnectionButton");
  EXPECT_TRUE(plc->isConnected());
  EXPECT_FALSE(text("workflowState").contains("Not connected"));

  EXPECT_TRUE(liveText("connectedInterfaces").contains("PLC_1"));
  EXPECT_TRUE(liveText("liveState").startsWith("PLC_1: Reset"));
}

TEST_F(WorkflowGuiTest, RefusedCommandIsShownUntilTheNextGoodOne) {
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  send(kPrepare);
  EXPECT_TRUE(waitFor([&] { return text("workflowError").contains("send Ready first"); }));
  EXPECT_TRUE(text("workflowError").startsWith("Error 307 InvalidCommand"));
  EXPECT_TRUE(liveText("liveError").startsWith("Error 307 InvalidCommand"));
  send(kReset);
  EXPECT_TRUE(waitFor([&] { return answer() == kReset; }));
  EXPECT_TRUE(text("workflowError").isEmpty());
  EXPECT_TRUE(runner.results().empty());        // the refused command was no run
}

TEST_F(WorkflowGuiTest, CompleteRunIsShownEverywhere) {
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  ASSERT_NO_FATAL_FAILURE(prepare());
  EXPECT_TRUE(text("workflowState").contains("App_1"));
  EXPECT_EQ(text("inIds"), "300 / 1");
  EXPECT_TRUE(text("inBytes").startsWith("04 00 00 00 01 2C 00 01"));
  EXPECT_TRUE(text("outBytes").startsWith("04 00 00 00 01 2C 00 01"));
  page.findChild<QDoubleSpinBox*>("offsetX")->setValue(20);
  page.findChild<QDoubleSpinBox*>("offsetYaw")->setValue(5);
  EXPECT_TRUE(liveBit("livePrepare"));
  EXPECT_FALSE(liveBit("liveScan"));
  EXPECT_TRUE(liveText("liveError").isEmpty());
  EXPECT_EQ(liveText("scanTitle"), "No scan yet");
  send(kScan);
  EXPECT_TRUE(waitFor([&] { return answer() == kScan; }));
  EXPECT_EQ(text("resultX"), "-");
  // only now
  EXPECT_TRUE(liveBit("liveScan"));
  EXPECT_TRUE(liveText("scanTitle").startsWith("Scan of App 'App_1' (PLC_1)"));
  send(kProcess);
  EXPECT_TRUE(waitFor([&] { return answer() == kDone; }));
  const PlcTelegram done = decode(fake->received());
  EXPECT_NEAR(done.pose.xMm, 20, 0.8);
  EXPECT_NEAR(done.pose.yawDeg, 5, 0.4);
  EXPECT_EQ(text("resultX"), QString("%1 mm").arg(done.pose.xMm, 0, 'f', 1));
  EXPECT_TRUE(page.findChild<QPlainTextEdit*>("workflowLog")->toPlainText().contains("Done: X "));

  EXPECT_TRUE(liveBit("liveDone"));
  EXPECT_TRUE(liveText("liveResult").startsWith("X "));
  EXPECT_TRUE(liveText("scanTitle").startsWith("Scan of"));
  // the refused command was no run
  EXPECT_EQ(liveText("runCounter"), "1");
  EXPECT_EQ(runner.runsOk(), 1);
  EXPECT_EQ(runner.runsFailed(), 0);
  EXPECT_EQ(table->rowCount(), 1);
  EXPECT_EQ(cell(0, 0), "1");
  const QDateTime ended = QDateTime::fromString(cell(0, 1), "yyyy-MM-dd  HH:mm:ss");
  ASSERT_TRUE(ended.isValid());
  EXPECT_LE(std::abs(ended.secsTo(QDateTime::currentDateTime())), 5);
  EXPECT_EQ(cell(0, 2), "300");
  EXPECT_EQ(cell(0, 3), "1");
  EXPECT_EQ(cell(0, 4), "Passed");
  EXPECT_EQ(cell(0, 5), QString::number(runner.results()[0].pose.xMm, 'f', 1));
  EXPECT_NEAR(cell(0, 5).toDouble(), 20, 0.8);
  EXPECT_NEAR(cell(0, 8).toDouble(), 5, 0.4);
  EXPECT_GT(cell(0, 11).toInt(), 0);
  send(kReset);                           // the next job starts without the old scan
  EXPECT_TRUE(waitFor([&] { return answer() == kReset; }));
  EXPECT_EQ(liveText("scanTitle"), "No scan yet");
  EXPECT_TRUE(liveText("liveResult").isEmpty());
}

TEST_F(WorkflowGuiTest, DisconnectingEndsTheJobButKeepsCounterAndOffset) {
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  ASSERT_NO_FATAL_FAILURE(prepare());
  page.findChild<QDoubleSpinBox*>("offsetX")->setValue(20);
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  send(kNoState);
  click("toggleConnectionButton");        // disconnecting ends the job
  EXPECT_FALSE(plc->isConnected());
  EXPECT_EQ(plc->output(), TelegramBytes{});
  EXPECT_TRUE(text("workflowState").contains("Not connected"));
  click("toggleConnectionButton");
  send(kScan);
  EXPECT_TRUE(waitFor([&] { return text("workflowError").contains("no App is prepared"); }));
  EXPECT_EQ(page.findChild<QDoubleSpinBox*>("offsetX")->value(), 20);
  EXPECT_EQ(runner.simulatedOffset(plc).xMm, 20);

  EXPECT_EQ(liveText("runCounter"), "1");    // survives a disconnect
}

TEST_F(WorkflowGuiTest, FailedRunIsCountedAndListedOnTop) {
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  ASSERT_NO_FATAL_FAILURE(prepare());
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  send(kReady);
  EXPECT_TRUE(waitFor([&] { return answer() == kReady; }));
  cam->disconnect();
  send(kPrepare);                         // fails: sensor not connected
  EXPECT_TRUE(waitFor([&] { return liveText("runCounter") == "2"; }));
  EXPECT_EQ(runner.runsFailed(), 1);
  EXPECT_TRUE(liveText("runDetail").contains("Failed: 1"));
  EXPECT_EQ(table->rowCount(), 2);
  EXPECT_EQ(cell(0, 0), "2");
  EXPECT_EQ(cell(0, 2), "300");
  EXPECT_EQ(cell(0, 4), "Failed (101 SensorConnectionError)");
  // newest on top
  EXPECT_EQ(cell(0, 5), "-");
  EXPECT_EQ(cell(0, 10), "-");
  EXPECT_EQ(cell(1, 0), "1");
  EXPECT_EQ(cell(1, 4), "Passed");
  { WorkflowRunner restarted(interfaces, apps, models, sensors); EXPECT_EQ(restarted.runsOk() + restarted.runsFailed(), 0); EXPECT_TRUE(restarted.results().empty()); }
}

TEST_F(WorkflowGuiTest, NumberOfResultsShownCanBeLimited) {
  auto* limit = results.findChild<QSpinBox*>("resultLimit");
  ASSERT_TRUE(limit);
  EXPECT_EQ(limit->minimum(), 1);
  EXPECT_EQ(limit->maximum(), 500);
  EXPECT_EQ(limit->value(), 100);
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  ASSERT_NO_FATAL_FAILURE(prepare());
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  EXPECT_EQ(table->rowCount(), 3);
  limit->setValue(2);                     // the newest stay
  EXPECT_EQ(table->rowCount(), 2);
  EXPECT_EQ(cell(0, 0), "3");
  EXPECT_EQ(cell(1, 0), "2");
  ASSERT_NO_FATAL_FAILURE(scanAndProcess());
  EXPECT_EQ(table->rowCount(), 2);        // a new run pushes the oldest one out
  EXPECT_EQ(cell(0, 0), "4");
  EXPECT_EQ(cell(1, 0), "3");
  limit->setValue(500);                   // hidden runs come back
  EXPECT_EQ(table->rowCount(), 4);
  EXPECT_EQ(cell(3, 0), "1");
}

TEST_F(WorkflowGuiTest, PlcSwitchedOffIsReported) {
  ASSERT_NO_FATAL_FAILURE(connectPlc());
  fake.reset();                           // the PLC is switched off
  EXPECT_TRUE(waitFor([&] { return !plc->isConnected(); }));
  EXPECT_FALSE(plc->linkError().empty());
  EXPECT_TRUE(waitFor([&] { return text("workflowError").startsWith("Error 304 ConnectionLost"); }));
  EXPECT_EQ(liveText("liveState"), "PLC_1: Not connected");
  EXPECT_TRUE(liveText("liveError").startsWith("Error 304 ConnectionLost"));
  interfaces.remove("PLC_1");             // a deleted interface is no longer served
  runner.poll();
}
