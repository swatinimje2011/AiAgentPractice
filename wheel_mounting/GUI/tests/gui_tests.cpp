// GUI tests of the main window, the Sensor and Communication Interface pages and the Live View.
#include "QtTest.h"

#include <unistd.h>

#include <QDateTime>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMouseEvent>
#include <QStatusBar>
#include <QSpinBox>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../../Communication/tests/FakePlc.h"
#include "Communication/CommInterfaceManager.h"
#include "GUI/Theme.h"
#include "GUI/AddItemDialog.h"
#include "GUI/AddSensorDialog.h"
#include "GUI/CalibrationWidget.h"
#include "GUI/CaptureWidget.h"
#include "GUI/CommunicationDetailPage.h"
#include "GUI/CommunicationTab.h"
#include "GUI/ConfigBinding.h"
#include "GUI/InterfaceImages.h"
#include "GUI/ItemTile.h"
#include "GUI/LiveViewTab.h"
#include "GUI/MainWindow.h"
#include "GUI/SensorDetailPage.h"
#include "GUI/SensorImages.h"
#include "GUI/SensorTab.h"
#include "GUI/SlideSwitch.h"
#include "GUI/WorkflowRunner.h"
#include "Sensor/SensorManager.h"

namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) {
  std::ifstream in(p);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

/// What a user does: type a text into a field (without leaving it).
static void typeText(QLineEdit* edit, const QString& t) { edit->setText(t); emit edit->textEdited(t); }

/// True if one of the tiles in `parent` shows this text.
static bool tileShows(QWidget* parent, const QString& text) {
  for (auto* t : parent->findChildren<wm::ItemTile*>())
    for (auto* l : t->findChildren<QLabel*>()) if (l->text() == text) return true;
  return false;
}

static QStringList tileTexts(wm::ItemTile* tile) {
  QStringList texts;
  for (auto* l : tile->findChildren<QLabel*>()) if (!l->text().isEmpty()) texts << l->text();
  return texts;
}

static void clickBack(QWidget* parent) {
  for (auto* b : parent->findChildren<QPushButton*>()) if (b->text().contains("Back")) b->click();
}

/// Tests that need a folder for configuration files (does not exist at the start).
class ConfigFolderTest : public ::testing::Test {
 protected:
  void SetUp() override { fs::remove_all(root); }
  void TearDown() override { fs::remove_all(root); }
  QString cfgPath() const { return QString::fromStdString(cfg.string()); }

  const fs::path root = fs::temp_directory_path() / ("wm_gui_cfg_" + std::to_string(::getpid()));
  const fs::path cfg = root / "Config";
};

// ---- Add Sensor dialog ----

TEST(AddSensorDialog, ValidatesTheName) {
  wm::SensorManager m;
  m.add("sim_ensenso", "Front Camera");
  m.add("sim_ensenso", "Ensenso_1");

  wm::AddSensorDialog dlg(m);
  auto* ok = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
  auto* name = dlg.findChild<QLineEdit*>();
  auto* types = dlg.findChild<QListWidget*>();

  EXPECT_EQ(types->count(), 1);        // the Ensenso is the only sensor type
  EXPECT_EQ(name->text(), "Ensenso_2");  // suggestion (Ensenso_1 is taken)
  EXPECT_TRUE(ok->isEnabled());
  name->setText("");
  EXPECT_FALSE(ok->isEnabled());           // empty name

  name->setText("Roof Camera");
  EXPECT_TRUE(ok->isEnabled());
  EXPECT_EQ(dlg.sensorName(), "Roof Camera");

  name->setText("front camera");     // duplicate, case-insensitive
  EXPECT_FALSE(ok->isEnabled());

  name->setText("Rear Camera");
  types->setCurrentRow(0);
  EXPECT_EQ(name->text(), "Rear Camera");  // a name the user typed is not overwritten
  EXPECT_TRUE(ok->isEnabled());
  EXPECT_EQ(dlg.typeId(), "sim_ensenso");
  EXPECT_FALSE(types->item(0)->icon().isNull());  // dialog shows a picture per type
}

// ---- Live View ----

TEST(LiveViewTab, ListsOnlyConnectedSensors) {
  wm::SensorManager lm;
  auto s1 = lm.add("sim_ensenso", "Ensenso_1").sensor;
  auto s2 = lm.add("sim_ensenso", "Ensenso_2").sensor;
  wm::CommInterfaceManager li;
  wm::ModelManager lmo;
  wm::ApplicationManager la;
  wm::WorkflowRunner lr(li, la, lmo, lm);
  wm::LiveViewTab live(lm, li, lr);
  auto* listed = live.findChild<QLabel*>("connectedSensors");
  EXPECT_TRUE(listed->text().contains("No sensor connected"));
  s2->connect();
  live.refresh();
  EXPECT_TRUE(listed->text().contains("Ensenso_2"));
  EXPECT_FALSE(listed->text().contains("Ensenso_1"));
  s1->connect();
  live.refresh();
  EXPECT_TRUE(listed->text().contains("Ensenso_2 (ID 2)"));
  EXPECT_TRUE(listed->text().contains("Ensenso_1 (ID 1)"));
  EXPECT_EQ(live.findChild<QLabel*>("scanTitle")->text(), "No scan yet");   // a connected sensor alone shows no 3D data
  lm.rename(s2, "Roof Camera");
  live.refresh();
  EXPECT_TRUE(listed->text().contains("Roof Camera"));
  lm.rename(s2, "Ensenso_2");
  s2->disconnect();
  s1->disconnect();
  live.refresh();
  EXPECT_TRUE(listed->text().contains("No sensor connected"));
}

// ---- Sensor detail page ----

class SensorDetailPageTest : public ::testing::Test {
 protected:
  void SetUp() override { detail.showSensor(s1); }
  wm::SensorManager lm;
  std::shared_ptr<wm::ISensor> s1 = lm.add("sim_ensenso", "Ensenso_1").sensor;
  std::shared_ptr<wm::ISensor> s2 = lm.add("sim_ensenso", "Ensenso_2").sensor;
  wm::SensorDetailPage detail{lm};
};

TEST_F(SensorDetailPageTest, SensorIdIsEditableAndValidated) {   // whole number >= 1, not used by another sensor
  auto* idEdit = detail.findChild<QLineEdit*>("sensorIdEdit");
  auto* idErr = detail.findChild<QLabel*>("idError");
  ASSERT_TRUE(idEdit);
  EXPECT_EQ(idEdit->text(), QString::number(s1->sensorId()));
  EXPECT_GE(s1->sensorId(), 1);
  const int original = s1->sensorId();
  int renamedSignals = 0;
  QObject::connect(&detail, &wm::SensorDetailPage::renamed, [&] { ++renamedSignals; });
  const auto typeId = [&](const QString& t) { typeText(idEdit, t); };
  for (const char* bad : {"0", "-4", "abc", "1.5", ""}) {
    typeId(bad);
    EXPECT_FALSE(idErr->text().isEmpty());                    // reason shown while typing
    emit idEdit->editingFinished();                     // invalid -> reverts
    EXPECT_EQ(idEdit->text(), QString::number(original));
    EXPECT_EQ(s1->sensorId(), original);
    EXPECT_TRUE(idErr->text().isEmpty());
  }
  EXPECT_EQ(renamedSignals, 0);
  typeId(QString::number(s2->sensorId()));
  EXPECT_TRUE(idErr->text().contains("already used"));
  emit idEdit->editingFinished();
  EXPECT_EQ(s1->sensorId(), original);
  typeId("4242");
  EXPECT_TRUE(idErr->text().isEmpty());
  emit idEdit->editingFinished();                       // valid -> applied
  EXPECT_EQ(s1->sensorId(), 4242);
  EXPECT_EQ(idEdit->text(), "4242");
  EXPECT_EQ(renamedSignals, 1);
  typeId("4242"); emit idEdit->editingFinished();       // same value again: nothing to save
  EXPECT_EQ(renamedSignals, 1);
}

TEST_F(SensorDetailPageTest, ConnectButton) {
  int changes = 0;
  QObject::connect(&detail, &wm::SensorDetailPage::connectionChanged, [&] { ++changes; });
  auto* toggle = detail.findChild<QPushButton*>("toggleConnectionButton");
  EXPECT_EQ(toggle->text(), "Connect");
  EXPECT_FALSE(s1->isConnected());
  toggle->click();
  EXPECT_TRUE(s1->isConnected());
  EXPECT_EQ(toggle->text(), "Disconnect");
  EXPECT_EQ(changes, 1);
  toggle->click();
  EXPECT_FALSE(s1->isConnected());
  EXPECT_EQ(toggle->text(), "Connect");
  EXPECT_EQ(changes, 2);
}

TEST_F(SensorDetailPageTest, NameIsEditableAndValidated) {
  lm.rename(s2, "Roof Camera");
  auto* edit = detail.findChild<QLineEdit*>("nameEdit");
  auto* err = detail.findChild<QLabel*>("nameError");
  int renames = 0;
  QObject::connect(&detail, &wm::SensorDetailPage::renamed, [&] { ++renames; });
  EXPECT_EQ(edit->text(), "Ensenso_1");
  EXPECT_TRUE(err->text().isEmpty());
  const auto typeName = [&](const QString& t) { typeText(edit, t); };
  typeName("roof CAMERA");                          // taken (case-insensitive)
  EXPECT_FALSE(err->text().isEmpty());
  emit edit->editingFinished();
  // reverted
  EXPECT_EQ(edit->text(), "Ensenso_1");
  EXPECT_TRUE(err->text().isEmpty());
  EXPECT_EQ(renames, 0);
  typeName("");
  EXPECT_FALSE(err->text().isEmpty());
  emit edit->editingFinished();
  EXPECT_EQ(s1->name(), "Ensenso_1");
  EXPECT_EQ(renames, 0);
  typeName("ensenso_1");                           // own name, other case: allowed
  EXPECT_TRUE(err->text().isEmpty());
  typeName("  Front Camera ");
  EXPECT_TRUE(err->text().isEmpty());
  emit edit->editingFinished();                    // applied and trimmed
  EXPECT_EQ(s1->name(), "Front Camera");
  EXPECT_EQ(edit->text(), "Front Camera");
  EXPECT_EQ(renames, 1);
  EXPECT_EQ(s1->serialNumber(), "ENS-000001");       // serial stays
}

TEST(SensorDetailPage, CalibrationTabOnlyForSensorsThatNeedIt) {
  wm::SensorManager dm;
  wm::SensorDetailPage page(dm);
  page.showSensor(dm.add("sim_ensenso", "Ensenso_1").sensor);
  auto* t = page.findChild<QTabWidget*>();
  EXPECT_EQ(t->count(), 3);
  EXPECT_EQ(t->tabText(0), "Properties");
  EXPECT_EQ(t->tabText(1), "Capture");
  EXPECT_EQ(t->tabText(2), "Calibration");
  EXPECT_TRUE(t->isTabVisible(2));                         // an Ensenso on the robot needs hand-eye calibration

  // a sensor that is not mounted on the robot (stand-in type for the test) has no Calibration tab
  struct FixedSensor : wm::ISensor {
    std::string id() const override { return "fixed"; }
    std::string displayName() const override { return "Fixed"; }
    std::string description() const override { return ""; }
    std::string namePrefix() const override { return "Fixed"; }
    std::string serialPrefix() const override { return "FIX"; }
    bool connect() override { on_ = true; return true; }
    void disconnect() override { on_ = false; }
    bool isConnected() const override { return on_; }
    wm::CloudPtr grabCloud() override { return nullptr; }
    bool on_ = false;
  };
  auto fixed = std::make_shared<FixedSensor>();
  fixed->setName("Fixed_1");
  page.showSensor(fixed);
  EXPECT_FALSE(t->isTabVisible(2));
  page.showSensor(dm.find("Ensenso_1"));
  EXPECT_TRUE(t->isTabVisible(2));
}

// ---- Configuration files ----

TEST_F(ConfigFolderTest, SetupIsSavedAndRestoredAcrossRestarts) {
  {
    wm::MainWindow w(QString::fromStdString(cfg.string()));
    EXPECT_TRUE(w.sensorManager().sensors().empty());
    EXPECT_TRUE(w.commManager().interfaces().empty());
    EXPECT_FALSE(fs::exists(cfg));                                  // nothing added yet -> no Config folder

    acceptDialogLater();                                      // add the suggested sensor "Ensenso_1"
    buttonWithText(&w, "Add Sensor...")->click();
    EXPECT_EQ(w.sensorManager().sensors().size(), 1);
    EXPECT_TRUE(fs::exists(cfg / "Sensor.json"));                   // the folder and all three files appear
    EXPECT_TRUE(fs::exists(cfg / "CommunicationInterface.json"));
    EXPECT_TRUE(fs::exists(cfg / "App.json"));
    EXPECT_NE(slurp(cfg / "Sensor.json").find("Ensenso_1"), std::string::npos);
    EXPECT_NE(slurp(cfg / "Sensor.json").find("ENS-000001"), std::string::npos);

    acceptDialogLater();                                      // add the suggested interface "KUKA_1"
    w.findChild<QPushButton*>("addInterfaceButton")->click();
    EXPECT_EQ(w.commManager().interfaces().size(), 1);
    EXPECT_NE(slurp(cfg / "CommunicationInterface.json").find("54600"), std::string::npos);

    // editing the port saves, too
    auto* ctab = w.findChild<wm::CommunicationTab*>();
    ctab->findChild<wm::ItemTile*>()->clicked();
    ctab->findChild<QSpinBox*>("portSpinBox")->setValue(7000);
    EXPECT_NE(slurp(cfg / "CommunicationInterface.json").find("7000"), std::string::npos);

    // a second sensor, then delete the first -> serial counter must survive
    acceptDialogLater();
    buttonWithText(&w, "Add Sensor...")->click();             // "Ensenso_2" / ENS-000002
    EXPECT_EQ(w.sensorManager().sensors().size(), 2);
    w.sensorManager().find("Ensenso_2")->connect();            // connection state is NOT saved
  }

  {
    wm::MainWindow w2(QString::fromStdString(cfg.string()));   // "restart"
    const auto sensors = w2.sensorManager().sensors();
    EXPECT_EQ(sensors.size(), 2);
    auto s1 = w2.sensorManager().find("Ensenso_1");
    auto s2 = w2.sensorManager().find("Ensenso_2");
    ASSERT_TRUE(s1);
    EXPECT_EQ(s1->serialNumber(), "ENS-000001");
    EXPECT_EQ(s1->id(), "sim_ensenso");
    ASSERT_TRUE(s2);
    EXPECT_EQ(s2->serialNumber(), "ENS-000002");
    // everything starts Disconnected
    ASSERT_TRUE(s1);
    ASSERT_TRUE(s2);
    EXPECT_FALSE(s1->isConnected());
    EXPECT_FALSE(s2->isConnected());
    auto k = w2.commManager().find("KUKA_1");
    ASSERT_TRUE(k);
    EXPECT_EQ(k->port(), 7000);
    EXPECT_EQ(k->id(), "kuka");
    EXPECT_FALSE(k->isConnected());

    // delete Ensenso_2, restart: its serial must not be handed out again
    acceptDialogLater(QMessageBox::Yes);
    for (auto* t : w2.findChild<wm::SensorTab*>()->findChildren<wm::ItemTile*>()) {
      bool isSecond = false;
      for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Ensenso_2") isSecond = true;
      if (isSecond) { t->findChild<QToolButton*>("deleteButton")->click(); break; }
    }
    EXPECT_EQ(w2.sensorManager().sensors().size(), 1);
  }

  {
    wm::MainWindow w3(QString::fromStdString(cfg.string()));
    EXPECT_EQ(w3.sensorManager().sensors().size(), 1);
    acceptDialogLater();
    buttonWithText(&w3, "Add Sensor...")->click();
    auto fresh = w3.sensorManager().find("Ensenso_2");
    // ENS-000002 is never reused
    ASSERT_TRUE(fresh);
    EXPECT_EQ(fresh->serialNumber(), "ENS-000003");
  }
}

TEST_F(ConfigFolderTest, DamagedFileIsSetAsideAndTheOthersStillLoad) {
  wm::ConfigStore(cfg).saveInterfaces({{"kuka", "KUKA_1", 54600}});
  std::ofstream(cfg / "Sensor.json") << "not json";
  wm::MainWindow w4(QString::fromStdString(cfg.string()));
  EXPECT_TRUE(w4.sensorManager().sensors().empty());
  EXPECT_TRUE(fs::exists(cfg / "Sensor.json.corrupt"));
  EXPECT_EQ(w4.commManager().interfaces().size(), 1);          // the other file is still fine
}

TEST_F(ConfigFolderTest, MissingPlcSimulatorIsReportedAndTheOptionIsKept) {
  const QString missing = cfgPath() + "/NoSuchProgram.out";
  {
    wm::MainWindow w(cfgPath(), missing);
    auto* option = w.findChild<QCheckBox*>("startWithPlcSimulator");
    ASSERT_TRUE(option);
    EXPECT_FALSE(option->isChecked());   // off until the user wants it
    option->click();
    auto* status = w.findChild<QLabel*>("plcSimulatorStatus");
    EXPECT_TRUE(waitFor([&] { return status->text().contains("NoSuchProgram.out"); }));
  }
  EXPECT_NE(slurp(cfg / "App.json").find("\"startWithPlcSimulator\": true"), std::string::npos);
  wm::MainWindow w2(cfgPath(), missing);
  EXPECT_TRUE(w2.findChild<QCheckBox*>("startWithPlcSimulator")->isChecked());
}

TEST(SlideSwitch, AClickMovesTheKnobAndChangesTheColour) {
  wm::SlideSwitch s("Option");
  s.setFocusPolicy(Qt::NoFocus);   // the images are compared without the focus frame
  s.resize(s.sizeHint());
  s.show();
  const auto at = [&](double x) { return s.grab().toImage().pixelColor(static_cast<int>(x), s.height() / 2); };
  const auto isGreen = [](const QColor& c) { return c.green() > c.blue() + 40; };
  EXPECT_FALSE(isGreen(at(12)));
  const QPointF middle(s.width() / 2.0, s.height() / 2.0);
  const auto click = [&] {
    for (auto type : {QEvent::MouseButtonPress, QEvent::MouseButtonRelease}) {
      QMouseEvent e(type, middle, s.mapToGlobal(middle), Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
      QCoreApplication::sendEvent(&s, &e);
    }
  };
  const QImage off = s.grab().toImage();
  click();
  EXPECT_TRUE(s.isChecked());
  EXPECT_TRUE(waitFor([&] { return isGreen(at(12)) && at(12).lightness() < at(50).lightness(); }, 2000));   // knob is on the right
  click();
  EXPECT_FALSE(s.isChecked());
  EXPECT_TRUE(waitFor([&] { return s.grab().toImage() == off; }, 2000));
}

// ---- Calibration tab: step 1 camera, step 2 hand-eye ----

class CalibrationWidgetTest : public ::testing::Test {
 protected:
  void SetUp() override {
    QObject::connect(&cal, &wm::CalibrationWidget::calibrationChanged, [this] { ++stored; });
    cal.setSensor(ens);
  }
  void connectSensor() { ens->connect(); cal.updateState(); }
  void calibrateCamera() {
    for (int i = 0; i < 9; ++i) btn("captureViewButton")->click();
    btn("calibrateCameraButton")->click();
    ASSERT_TRUE(text("cameraResult").contains("Camera calibrated"));
  }
  QPushButton* btn(const char* n) { return cal.findChild<QPushButton*>(n); }
  QString text(const char* n) { return cal.findChild<QLabel*>(n)->text(); }

  wm::SensorManager km;
  std::shared_ptr<wm::ISensor> ens = km.add("sim_ensenso", "Ensenso_1").sensor;
  int stored = 0;
  wm::CalibrationWidget cal;
};

TEST_F(CalibrationWidgetTest, NothingWorksWhileDisconnected) {
  for (auto n : {"captureViewButton", "calibrateCameraButton", "capturePoseButton", "calibrateHandEyeButton"})
    EXPECT_FALSE(btn(n)->isEnabled());                                 // disconnected: nothing works
  EXPECT_TRUE(text("calibrationHint").contains("disconnected"));
}

TEST_F(CalibrationWidgetTest, CameraThenHandEye) {
  connectSensor();
  EXPECT_TRUE(btn("captureViewButton")->isEnabled());
  EXPECT_FALSE(btn("calibrateCameraButton")->isEnabled());             // needs 8 views
  EXPECT_FALSE(btn("capturePoseButton")->isEnabled());                 // hand-eye needs the camera calibrated first
  EXPECT_TRUE(text("cameraResult").contains("not calibrated"));
  EXPECT_TRUE(text("handEyeResult").contains("not calibrated"));

  for (int i = 0; i < 7; ++i) btn("captureViewButton")->click();
  EXPECT_FALSE(btn("calibrateCameraButton")->isEnabled());
  EXPECT_TRUE(text("viewCount").contains("captured: 7"));
  for (int i = 0; i < 9; ++i) btn("captureViewButton")->click(); // 16 views
  EXPECT_TRUE(btn("calibrateCameraButton")->isEnabled());
  EXPECT_FALSE(cal.findChild<QLabel*>("calibrationImage")->pixmap().isNull());   // the simulated view is shown

  btn("calibrateCameraButton")->click();
  EXPECT_TRUE(text("cameraResult").contains("Camera calibrated"));
  EXPECT_EQ(stored, 1);
  EXPECT_NE(ens->calibrationJson().find("\"camera\""), std::string::npos);  // stored with the sensor
  EXPECT_TRUE(btn("capturePoseButton")->isEnabled());                  // step 2 unlocked
  EXPECT_FALSE(btn("calibrateHandEyeButton")->isEnabled());

  for (int i = 0; i < 12; ++i) btn("capturePoseButton")->click();
  EXPECT_TRUE(btn("calibrateHandEyeButton")->isEnabled());
  EXPECT_TRUE(text("poseCount").contains("captured: 12"));
  btn("calibrateHandEyeButton")->click();
  EXPECT_TRUE(text("handEyeResult").contains("Hand-eye calibrated"));
  EXPECT_EQ(stored, 2);
  EXPECT_NE(ens->calibrationJson().find("\"handEye\""), std::string::npos);

  btn("captureViewButton")->click();                             // calibrating the camera again ...
  btn("calibrateCameraButton")->click();                         // (17 views) ...
  EXPECT_TRUE(text("handEyeResult").contains("not calibrated"));       // ... makes the old hand-eye result obsolete
  EXPECT_TRUE(text("poseCount").contains("captured: 0"));
}

TEST_F(CalibrationWidgetTest, RecalibrateAsksAndStartsOver) {
  connectSensor();
  ASSERT_NO_FATAL_FAILURE(calibrateCamera());
  EXPECT_TRUE(btn("recalibrateButton")->isEnabled());
  EXPECT_FALSE(ens->calibrationJson().empty());
  const int storedBefore = stored;
  acceptDialogLater(QMessageBox::No);
  btn("recalibrateButton")->click();                             // "No" keeps everything
  EXPECT_TRUE(text("cameraResult").contains("Camera calibrated"));
  EXPECT_FALSE(ens->calibrationJson().empty());
  EXPECT_EQ(stored, storedBefore);
  acceptDialogLater(QMessageBox::Yes);
  btn("recalibrateButton")->click();                             // "Yes" starts over
  EXPECT_TRUE(text("cameraResult").contains("not calibrated"));
  EXPECT_TRUE(text("handEyeResult").contains("not calibrated"));
  EXPECT_TRUE(text("viewCount").contains("captured: 0"));
  EXPECT_TRUE(text("poseCount").contains("captured: 0"));
  // stored result deleted and saved
  EXPECT_TRUE(ens->calibrationJson().empty());
  EXPECT_EQ(stored, storedBefore + 1);
  EXPECT_FALSE(btn("recalibrateButton")->isEnabled());                 // nothing left to discard
  EXPECT_FALSE(btn("capturePoseButton")->isEnabled());
  EXPECT_TRUE(btn("captureViewButton")->isEnabled());
  for (int i = 0; i < 9; ++i) btn("captureViewButton")->click(); // ... and a new calibration can be made
  btn("calibrateCameraButton")->click();
  EXPECT_TRUE(text("cameraResult").contains("Camera calibrated"));
  EXPECT_FALSE(ens->calibrationJson().empty());

  ens->disconnect();
  cal.updateState();
  EXPECT_FALSE(btn("captureViewButton")->isEnabled());                 // disconnecting locks it again
  EXPECT_TRUE(text("cameraResult").contains("Camera calibrated"));     // but the stored result is still shown
}

TEST_F(CalibrationWidgetTest, ResultIsRestoredAfterARestart) {
  connectSensor();
  ASSERT_NO_FATAL_FAILURE(calibrateCamera());
  const fs::path dir = fs::temp_directory_path() / ("wm_gui_cal_" + std::to_string(::getpid()));
  wm::ConfigStore store(dir);
  wm::CommInterfaceManager noInterfaces;
  wm::ModelManager noModels;
  wm::ApplicationManager noApps;
  {
    wm::ConfigBinding binding(store, km, noInterfaces, noModels, noApps);
    EXPECT_TRUE(binding.save().empty());
  }
  wm::SensorManager km2;
  {
    wm::ConfigBinding binding(store, km2, noInterfaces, noModels, noApps);
    EXPECT_TRUE(binding.restore().empty());
  }
  auto back = km2.find("Ensenso_1");
  ASSERT_TRUE(back);
  EXPECT_EQ(back->calibrationJson(), ens->calibrationJson());
  wm::CalibrationWidget cal2;
  cal2.setSensor(back);
  EXPECT_TRUE(cal2.findChild<QLabel*>("cameraResult")->text().contains("Camera calibrated"));   // shown right after loading
  fs::remove_all(dir);
}

TEST_F(CalibrationWidgetTest, SeparatorCanBeDraggedAndTheImageFollows) {
  connectSensor();
  cal.resize(1200, 750);
  cal.show();
  btn("captureViewButton")->click();
  auto* split = cal.findChild<QSplitter*>("calibrationSplitter");
  auto* scroll = cal.findChild<QScrollArea*>();
  auto* image = cal.findChild<QLabel*>("calibrationImage");
  const int width = scroll->width(), picture = image->pixmap().width();
  split->setSizes({width + 200, image->width() - 200});
  QCoreApplication::processEvents();
  EXPECT_EQ(scroll->width(), width + 200);
  EXPECT_LT(image->pixmap().width(), picture);
  split->setSizes({10, 2000});                       // as narrow as possible: nothing is cut off
  QCoreApplication::processEvents();
  EXPECT_EQ(scroll->horizontalScrollBar()->maximum(), 0);
}

// ---- Main window ----

class MainWindowTest : public ConfigFolderTest {
 protected:
  void TearDown() override {
    EXPECT_FALSE(fs::exists(root));   // just looking at pages writes no configuration
    ConfigFolderTest::TearDown();
  }
  wm::MainWindow w{cfgPath()};
  QListWidget* nav = w.findChild<QListWidget*>("navigation");
};

TEST_F(MainWindowTest, HeadlineFollowsTheSelectedPage) {
  EXPECT_EQ(nav->count(), 7);
  nav->setCurrentRow(0);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Live View");
  nav->setCurrentRow(1);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Sensor Setup");
  nav->setCurrentRow(2);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Communication Interface Setup");
  nav->setCurrentRow(3);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Model Setup");
  nav->setCurrentRow(4);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - App Setup");
  nav->setCurrentRow(5);
  EXPECT_EQ(nav->currentItem()->text(), "Result");
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Result");
  nav->setCurrentRow(6);
  EXPECT_EQ(nav->currentItem()->text(), "Settings");
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Settings");
  nav->setCurrentRow(0);
  EXPECT_EQ(w.windowTitle(), "Automatic Wheel Mounting - Live View");
}

TEST_F(MainWindowTest, ClockIsShownOnEveryPageAndRuns) {
  w.show();
  auto* clock = w.findChild<QLabel*>("clock");
  ASSERT_TRUE(clock);
  const QString format = "yyyy-MM-dd  HH:mm:ss";
  for (int page = 0; page < nav->count(); ++page) {
    nav->setCurrentRow(page);
    w.statusBar()->showMessage("Configuration saved");   // a message does not cover it
    QCoreApplication::processEvents();
    EXPECT_TRUE(clock->isVisible());
    const QPoint corner = clock->mapTo(&w, clock->rect().bottomRight());
    EXPECT_GT(corner.x(), w.width() - 40);
    EXPECT_GT(corner.y(), w.height() - 20);
  }
  const QDateTime first = QDateTime::fromString(clock->text(), format);
  ASSERT_TRUE(first.isValid());
  EXPECT_LE(std::abs(first.secsTo(QDateTime::currentDateTime())), 2);
  EXPECT_TRUE(waitFor([&] { return QDateTime::fromString(clock->text(), format) > first; }, 3000));
}

TEST_F(MainWindowTest, SidebarWidthCanBeDragged) {
  w.resize(1500, 650);                                   // room to widen the sidebar
  w.show();
  auto* split = w.findChild<QSplitter*>("mainSplitter");
  ASSERT_TRUE(split);
  EXPECT_EQ(split->count(), 2);
  EXPECT_FALSE(split->childrenCollapsible());
  const int before = nav->width();
  EXPECT_GE(before, nav->fontMetrics().horizontalAdvance("Communication Interface"));  // text fits at start
  const int usable = split->width() - split->handleWidth();
  split->setSizes({before + 150, usable - before - 150});
  QCoreApplication::processEvents();
  EXPECT_EQ(nav->width(), before + 150);                  // sidebar widened
  split->setSizes({40, usable - 40});
  QCoreApplication::processEvents();
  EXPECT_GE(nav->width(), 80);                            // but not squeezed away
}

// ---- Capture tab ----

TEST(CaptureWidget, GrabScanStop) {
  wm::SensorManager cm;
  auto cs = cm.add("sim_ensenso", "Ensenso_1").sensor;
  wm::CaptureWidget cap;
  cap.show();
  cap.setSensor(cs);
  auto* grab = cap.findChild<QPushButton*>("grabButton");
  auto* scan = cap.findChild<QPushButton*>("scanButton");
  auto* stop = cap.findChild<QPushButton*>("stopButton");
  auto* status = cap.findChild<QLabel*>("captureStatus");

  // disconnected
  EXPECT_FALSE(grab->isEnabled());
  EXPECT_FALSE(scan->isEnabled());
  EXPECT_FALSE(stop->isEnabled());
  EXPECT_TRUE(status->text().contains("disconnected"));

  cs->connect();
  cap.updateState();
  EXPECT_TRUE(grab->isEnabled());
  EXPECT_TRUE(scan->isEnabled());
  EXPECT_FALSE(stop->isEnabled());
  EXPECT_EQ(status->text(), "Ready");                 // stale "disconnected" text is gone

  grab->click();                                    // one frame
  EXPECT_TRUE(waitFor([&] { return status->text().startsWith("Grabbed"); }));
  EXPECT_FALSE(cap.isScanning());

  scan->click();                                    // continuous
  EXPECT_TRUE(cap.isScanning());
  EXPECT_FALSE(grab->isEnabled());
  EXPECT_FALSE(scan->isEnabled());
  EXPECT_TRUE(stop->isEnabled());
  EXPECT_TRUE(waitFor([&] { return status->text().contains("fps"); }));

  stop->click();
  EXPECT_FALSE(cap.isScanning());
  EXPECT_TRUE(grab->isEnabled());
  EXPECT_TRUE(scan->isEnabled());
  EXPECT_FALSE(stop->isEnabled());
  EXPECT_EQ(status->text(), "Stopped");

  scan->click();                                    // hiding the tab stops a running scan
  EXPECT_TRUE(cap.isScanning());
  cap.hide();
  EXPECT_FALSE(cap.isScanning());

  cap.show();
  scan->click();                                    // disconnecting stops it too
  cs->disconnect();
  cap.updateState();
  EXPECT_FALSE(cap.isScanning());
  EXPECT_FALSE(grab->isEnabled());
  EXPECT_FALSE(scan->isEnabled());
}

// ---- Communication Interface tab ----

TEST(CommunicationTab, AddDialog) {
  wm::CommInterfaceManager im;
  wm::CommunicationTab ctab(im);
  auto* tiles = ctab.findChild<QListWidget*>();
  EXPECT_EQ(tiles->count(), 0);

  // Add dialog: all 3 types listed, suggested name follows the type, duplicates are refused.
  // `takenName` is typed first: it must disable OK.
  const auto fillDialog = [](const char* name, int typeRow, const char* takenName = nullptr) {
    QTimer::singleShot(0, [=] {
      auto* d = qobject_cast<wm::AddItemDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      auto* list = d->findChild<QListWidget*>();
      auto* edit = d->findChild<QLineEdit*>();
      auto* ok = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
      EXPECT_EQ(list->count(), 3);
      list->setCurrentRow(typeRow);
      if (takenName) {
        edit->setText(takenName);
        EXPECT_FALSE(ok->isEnabled());
      }
      edit->setText(name);
      ok->click();
    });
  };

  auto* addBtn = ctab.findChild<QPushButton*>("addInterfaceButton");
  fillDialog("Main PLC", 2);
  addBtn->click();
  ASSERT_EQ(im.interfaces().size(), 1);
  EXPECT_EQ(im.find("Main PLC")->id(), "plc64");
  EXPECT_EQ(tiles->count(), 1);

  // dialog suggests KUKA_1 for the KUKA type
  QTimer::singleShot(0, [] {
    auto* d = qobject_cast<wm::AddItemDialog*>(QApplication::activeModalWidget());
    if (!d) return;
    d->findChild<QListWidget*>()->setCurrentRow(0);
    EXPECT_EQ(d->findChild<QLineEdit*>()->text(), "KUKA_1");
    d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
  });
  addBtn->click();
  fillDialog("ABB Cell", 1, "Main PLC");
  addBtn->click();
  EXPECT_EQ(im.interfaces().size(), 3);
  EXPECT_EQ(im.find("KUKA_1")->id(), "kuka");
  EXPECT_EQ(im.find("ABB Cell")->id(), "abb");
  EXPECT_EQ(tiles->count(), 3);
}

/// Main PLC, KUKA_1 and ABB Cell; the tab shows the overview.
class CommunicationTabTest : public ::testing::Test {
 protected:
  CommunicationTabTest() {
    im.add("plc64", "Main PLC");
    im.add("kuka", "KUKA_1");
    im.add("abb", "ABB Cell");
    ctab = std::make_unique<wm::CommunicationTab>(im);
    page = ctab->findChild<wm::CommunicationDetailPage*>();
    port = page->findChild<QSpinBox*>("portSpinBox");
    cpages = ctab->findChildren<QStackedWidget*>().first();
  }
  wm::ItemTile* firstTile() { return ctab->findChildren<wm::ItemTile*>().first(); }   // Main PLC
  void openMainPlc() { emit firstTile()->clicked(); }

  wm::CommInterfaceManager im;
  std::unique_ptr<wm::CommunicationTab> ctab;
  wm::CommunicationDetailPage* page;
  QSpinBox* port;
  QStackedWidget* cpages;
};

TEST_F(CommunicationTabTest, TileOpensTheOverviewWithAnEditablePort) {
  EXPECT_EQ(cpages->currentIndex(), 0);
  openMainPlc();
  EXPECT_EQ(cpages->currentIndex(), 1);
  EXPECT_EQ(port->value(), 2000);
  bool nameShown = false;
  for (auto* l : page->findChildren<QLabel*>()) if (l->text() == "Main PLC") nameShown = true;
  EXPECT_TRUE(nameShown);
  port->setValue(1234);
  EXPECT_EQ(im.find("Main PLC")->port(), 1234);
  clickBack(page);
  EXPECT_EQ(cpages->currentIndex(), 0);
  openMainPlc();                                     // reopening shows the stored value
  EXPECT_EQ(port->value(), 1234);
}

TEST_F(CommunicationTabTest, ConnectButtonAndStatusDot) {
  openMainPlc();
  auto* toggle = page->findChild<QPushButton*>("toggleConnectionButton");
  EXPECT_EQ(toggle->text(), "Connect");
  EXPECT_FALSE(im.find("Main PLC")->isConnected());
  EXPECT_TRUE(port->isEnabled());
  auto dotImage = [&] {   // colour of the dot in front of "Connected" on the tile
    for (auto* t : ctab->findChildren<wm::ItemTile*>())
      if (auto* d = t->findChild<QLabel*>("statusDot")) return d->property("dotColor").value<QColor>();
    return QColor();
  };
  const QColor before = dotImage();
  int emptyPort = 0;
  { FakePlc gone; emptyPort = gone.port(); }
  port->setValue(emptyPort);                         // no PLC there: a message, and it stays disconnected
  QString message;
  QTimer::singleShot(0, [&message] {
    if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) { message = box->text(); box->accept(); }
  });
  toggle->click();
  flushDeletes();
  EXPECT_TRUE(message.contains("No PLC / robot answers"));
  EXPECT_FALSE(im.find("Main PLC")->isConnected());
  EXPECT_EQ(toggle->text(), "Connect");
  EXPECT_EQ(dotImage(), before);
  EXPECT_TRUE(port->isEnabled());
  FakePlc fake;
  port->setValue(fake.port());
  toggle->click();
  EXPECT_TRUE(im.find("Main PLC")->isConnected());
  EXPECT_EQ(toggle->text(), "Disconnect");
  EXPECT_FALSE(port->isEnabled());                         // port locked while connected
  flushDeletes();
  // tile status dot turned green
  EXPECT_NE(dotImage(), before);
  EXPECT_EQ(dotImage(), wm::connectionColor(true));
  toggle->click();
  EXPECT_FALSE(im.find("Main PLC")->isConnected());
  EXPECT_EQ(toggle->text(), "Connect");
  EXPECT_TRUE(port->isEnabled());
  flushDeletes();
  EXPECT_EQ(dotImage(), before);
}

TEST_F(CommunicationTabTest, NameIsEditableAndValidated) {
  openMainPlc();
  port->setValue(1234);
  auto* nameEdit = page->findChild<QLineEdit*>("nameEdit");
  auto* nameErr = page->findChild<QLabel*>("nameError");
  EXPECT_EQ(nameEdit->text(), "Main PLC");
  EXPECT_TRUE(nameErr->text().isEmpty());
  const auto typeName = [&](const QString& t) { typeText(nameEdit, t); };
  typeName("abb cell");                              // taken by another interface (case-insensitive)
  EXPECT_FALSE(nameErr->text().isEmpty());
  emit nameEdit->editingFinished();                  // invalid -> reverts, nothing changed
  EXPECT_EQ(nameEdit->text(), "Main PLC");
  EXPECT_TRUE(nameErr->text().isEmpty());
  EXPECT_TRUE(im.find("Main PLC"));
  typeName("");                                      // empty
  EXPECT_FALSE(nameErr->text().isEmpty());
  emit nameEdit->editingFinished();
  ASSERT_NE(im.find("Main PLC"), nullptr);
  typeName("main plc");                              // own name (other case) is allowed
  EXPECT_TRUE(nameErr->text().isEmpty());
  typeName("Control PLC");
  EXPECT_TRUE(nameErr->text().isEmpty());
  emit nameEdit->editingFinished();                  // valid -> applied
  EXPECT_EQ(im.find("Main PLC"), nullptr);
  EXPECT_TRUE(im.find("Control PLC"));
  EXPECT_EQ(im.find("Control PLC")->port(), 1234);
  flushDeletes();                                    // old tiles are gone
  EXPECT_TRUE(tileShows(ctab.get(), "Control PLC"));       // the tile shows the new name
}

TEST_F(CommunicationTabTest, TileShowsNameAndStatusAndDeletesAfterConfirmation) {
  auto* tiles = ctab->findChild<QListWidget*>();
  const auto texts = tileTexts(firstTile());
  ASSERT_EQ(texts.size(), 2);
  EXPECT_EQ(texts[1], "Connected");
  acceptDialogLater(QMessageBox::No);
  firstTile()->findChild<QToolButton*>("deleteButton")->click();
  EXPECT_EQ(im.interfaces().size(), 3);
  acceptDialogLater(QMessageBox::Yes);
  firstTile()->findChild<QToolButton*>("deleteButton")->click();
  EXPECT_EQ(im.interfaces().size(), 2);
  EXPECT_EQ(tiles->count(), 2);
}

TEST(Images, EveryTypeHasItsOwnPicture) {
  EXPECT_FALSE(wm::sensorImage("sim_ensenso", 64).isNull());
  EXPECT_FALSE(wm::interfaceImage("kuka", 64).isNull());
  EXPECT_FALSE(wm::interfaceImage("abb", 64).isNull());
  EXPECT_FALSE(wm::interfaceImage("plc64", 64).isNull());
  EXPECT_NE(wm::interfaceImage("kuka", 64).toImage(), wm::interfaceImage("abb", 64).toImage());
}

// ---- Sensor tab ----

/// Ensenso_1 (disconnected, not calibrated); the tab shows the overview.
class SensorTabTest : public ::testing::Test {
 protected:
  SensorTabTest() {
    tm.add("sim_ensenso", "Ensenso_1");
    tab = std::make_unique<wm::SensorTab>(tm);
    pages = tab->findChildren<QStackedWidget*>().first();   // outer overview/detail stack
    tiles = tab->findChild<QListWidget*>();
    table = tab->findChild<QTableWidget*>();
  }
  wm::ItemTile* tile() { return tab->findChild<wm::ItemTile*>(); }
  void refreshOverview() {   // going back to the overview refreshes it
    emit table->cellClicked(0, 0);
    clickBack(tab.get());
    flushDeletes();
  }

  wm::SensorManager tm;
  std::unique_ptr<wm::SensorTab> tab;
  QStackedWidget* pages;
  QListWidget* tiles;
  QTableWidget* table;
};

TEST_F(SensorTabTest, TileShowsNameAndStatus) {
  EXPECT_EQ(tiles->count(), 1);
  EXPECT_EQ(table->rowCount(), 1);
  EXPECT_EQ(tileTexts(tile()), QStringList({"Ensenso_1", "Connected", "Calibrated"}));
}

TEST_F(SensorTabTest, TileAndListRowOpenTheDetailPage) {
  EXPECT_EQ(pages->currentIndex(), 0);
  emit tile()->clicked();
  EXPECT_EQ(pages->currentIndex(), 1);                 // detail page shown
  EXPECT_EQ(tab->findChild<QPushButton*>("deleteButton"), nullptr);  // no delete button there
  clickBack(tab.get());
  EXPECT_EQ(pages->currentIndex(), 0);
  emit table->cellClicked(0, 0);                     // list view rows open it too
  EXPECT_EQ(pages->currentIndex(), 1);
}

TEST(StatusColors, RedYellowGreen) {
  using wm::CalibrationLevel;
  EXPECT_NE(wm::calibrationColor(CalibrationLevel::None), wm::calibrationColor(CalibrationLevel::IntrinsicOnly));
  EXPECT_NE(wm::calibrationColor(CalibrationLevel::IntrinsicOnly), wm::calibrationColor(CalibrationLevel::Full));
  EXPECT_EQ(wm::calibrationColor(CalibrationLevel::None), QColor(220, 53, 69));
  EXPECT_EQ(wm::calibrationColor(CalibrationLevel::IntrinsicOnly), QColor(241, 196, 15));
  EXPECT_EQ(wm::calibrationColor(CalibrationLevel::Full), QColor(46, 204, 113));
  EXPECT_EQ(wm::connectionColor(true), QColor(46, 204, 113));
  EXPECT_EQ(wm::connectionColor(false), QColor(220, 53, 69));
}

TEST_F(SensorTabTest, CalibrationStatusInTileAndList) {
  using wm::CalibrationLevel;
  // tile: two lines below the name, each with a dot in the state's colour
  auto statusLines = [&](wm::ItemTile* tile) {
    QList<QPair<QString, QColor>> out;
    for (auto* line : tile->findChildren<QWidget*>("statusLine"))
      out.append({line->findChild<QLabel*>("statusText")->text(), line->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>()});
    return out;
  };
  const auto lines = statusLines(tile());
  ASSERT_EQ(lines.size(), 2);
  EXPECT_EQ(lines[0].first, "Connected");
  EXPECT_EQ(lines[1].first, "Calibrated");
  EXPECT_EQ(lines[0].second, wm::connectionColor(false));
  EXPECT_EQ(lines[1].second, wm::calibrationColor(CalibrationLevel::None));

  auto ens = tm.find("Ensenso_1");
  EXPECT_EQ(table->item(0, 4)->text(), "Not calibrated");
  ens->setCalibrationJson(R"({"camera":{}})");
  refreshOverview();
  EXPECT_EQ(table->item(0, 4)->text(), "Only intrinsic calibrated");
  EXPECT_EQ(statusLines(tile())[1].second, QColor(241, 196, 15));
  ens->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  refreshOverview();
  EXPECT_EQ(table->item(0, 4)->text(), "Fully calibrated");
  EXPECT_EQ(statusLines(tile())[1].second, QColor(46, 204, 113));
  ens->setCalibrationJson("");
  refreshOverview();
  EXPECT_EQ(table->item(0, 4)->text(), "Not calibrated");
}

TEST_F(SensorTabTest, ConnectingUpdatesTheOverview) {
  emit table->cellClicked(0, 0);
  tab->findChild<QPushButton*>("toggleConnectionButton")->click();
  EXPECT_TRUE(tm.find("Ensenso_1")->isConnected());
  EXPECT_EQ(table->item(0, 3)->text(), "Connected");
}

TEST_F(SensorTabTest, TileShowsTheNewNameAfterARename) {
  auto sensor = tm.find("Ensenso_1");
  emit tile()->clicked();
  EXPECT_EQ(pages->currentIndex(), 1);
  auto* edit = tab->findChild<QLineEdit*>("nameEdit");
  typeText(edit, "Left Camera");
  emit edit->editingFinished();
  flushDeletes();
  EXPECT_TRUE(tileShows(tab.get(), "Left Camera"));
  EXPECT_EQ(tm.find("Left Camera"), sensor);
  EXPECT_EQ(tm.find("Ensenso_1"), nullptr);
}

TEST_F(SensorTabTest, TrashIconAsksBeforeDeleting) {
  auto victim = tm.find("Ensenso_1");
  victim->connect();
  acceptDialogLater(QMessageBox::No);
  tile()->findChild<QToolButton*>("deleteButton")->click();
  EXPECT_EQ(tm.sensors().size(), 1);
  EXPECT_TRUE(victim->isConnected());
  acceptDialogLater(QMessageBox::Yes);
  tile()->findChild<QToolButton*>("deleteButton")->click();
  EXPECT_TRUE(tm.sensors().empty());
  EXPECT_FALSE(victim->isConnected());
  EXPECT_EQ(pages->currentIndex(), 0);
  EXPECT_EQ(tiles->count(), 0);
  EXPECT_EQ(table->rowCount(), 0);
}

TEST_F(SensorTabTest, ListViewHasATrashButtonPerRow) {
  acceptDialogLater(QMessageBox::Yes);
  auto* rowTrash = qobject_cast<QToolButton*>(table->cellWidget(0, 6));
  ASSERT_NE(rowTrash, nullptr);
  rowTrash->click();
  EXPECT_TRUE(tm.sensors().empty());
  EXPECT_EQ(table->rowCount(), 0);
}

TEST(Theme, ColoursTheApplicationAndKeepsTheStateColours) {
  using namespace wm;
  const QString style = qApp->style()->objectName(), sheet = qApp->styleSheet();
  const QPalette before = qApp->palette();
  applyTheme(*qApp);
  EXPECT_EQ(qApp->palette().color(QPalette::Window), QColor(theme::kPage));
  EXPECT_EQ(qApp->palette().color(QPalette::Highlight), QColor(theme::kAccent));
  EXPECT_FALSE(qApp->styleSheet().contains('@'));   // every colour name was replaced
  {
    QPushButton add("Add"), other("Other");
    add.setProperty("primary", true);
    for (auto* b : {&add, &other}) b->resize(120, 30);
    const auto fill = [](QPushButton& b) { return b.grab().toImage().pixelColor(8, 15); };
    EXPECT_EQ(fill(add), QColor(theme::kAccent));
    EXPECT_EQ(fill(other), QColor(theme::kCard));
    EXPECT_NE(connectionColor(true), connectionColor(false));
  }
  qApp->setStyleSheet(sheet);
  qApp->setPalette(before);
  qApp->setStyle(style);
}
