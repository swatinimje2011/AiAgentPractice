// GUI tests of the Model tab (capture + save a wheel model) and the App tab (ZeroMeasurement).
#include "QtTest.h"

#include <unistd.h>

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QToolButton>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "../../Communication/tests/FakePlc.h"
#include "GUI/AddAppDialog.h"
#include "GUI/AddModelDialog.h"
#include "GUI/AppDetailPage.h"
#include "GUI/AppTab.h"
#include "GUI/CloudView.h"
#include "GUI/ConfigBinding.h"
#include "GUI/ItemTile.h"
#include "GUI/MainWindow.h"
#include "GUI/ModelDetailPage.h"
#include "GUI/ModelTab.h"
#include "GUI/SensorImages.h"
#include "GUI/SensorTab.h"
#include "GUI/WheelDataForm.h"

using namespace wm;
namespace fs = std::filesystem;

static std::string slurp(const fs::path& p) { std::ifstream in(p); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static QColor dotColor(QWidget* w) { return w->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>(); }
static void choose(QComboBox* combo, int index) { combo->setCurrentIndex(index); emit combo->activated(index); }
static void clickBack(QWidget* parent) {
  for (auto* b : parent->findChildren<QPushButton*>()) if (b->text().startsWith("< Back")) b->click();
}

/// The main window with an empty folder for its configuration.
struct TestWindow : MainWindow {
  explicit TestWindow(const fs::path& cfg) : MainWindow(QString::fromStdString(cfg.string())) {
    resize(1500, 800);
    show();
  }
  SensorManager& sensors() { return const_cast<SensorManager&>(sensorManager()); }

  QListWidget* nav = findChild<QListWidget*>("navigation");
  SensorTab* sensorTab = findChild<SensorTab*>();
  ModelTab* modelTab = findChild<ModelTab*>();
  AppTab* appTab = findChild<AppTab*>();

  /// Adds the suggested sensor / model through the dialogs.
  void addSensor() {
    nav->setCurrentRow(1);
    acceptDialogLater();
    buttonWithText(this, "Add Sensor...")->click();
  }
  void addModel() {
    nav->setCurrentRow(3);
    acceptDialogLater();
    modelTab->findChild<QPushButton*>("addModelButton")->click();
  }
  /// The detail page of the first model, showing the Capture tab.
  ModelDetailPage* openCapture() {
    emit modelTab->findChild<ItemTile*>()->clicked();
    auto* detail = modelTab->findChild<ModelDetailPage*>();
    detail->findChild<QTabWidget*>()->setCurrentIndex(1);
    return detail;
  }
};

class ModelAppTest : public ::testing::Test {
 protected:
  ModelAppTest() { fs::remove_all(root); }
  ~ModelAppTest() override { fs::remove_all(root); }

  const fs::path root = fs::temp_directory_path() / ("wm_gui_model_" + std::to_string(::getpid()));
  const fs::path cfg = root / "Config";
};

/// The configuration holds Ensenso_1 (calibrated) and the valid model Wheel_1 (MDL-0001).
class SavedModelTest : public ModelAppTest {
 protected:
  SavedModelTest() {
    TestWindow w(cfg);
    w.addSensor();
    auto sensor = w.sensors().find("Ensenso_1");
    sensor->connect();
    sensor->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    w.addModel();
    auto* detail = w.openCapture();
    choose(detail->findChild<QComboBox*>("sensorCombo"), 1);
    detail->findChild<QPushButton*>("captureButton")->click();
    detail->findChild<QPushButton*>("saveModelButton")->click();
    EXPECT_TRUE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
  }
};

TEST(SensorReadiness, NeedsConnectionAndFullCalibration) {
  SensorManager sm;
  auto s = sm.add("sim_ensenso", "Ensenso_1").sensor;
  EXPECT_FALSE(sensorReadiness(nullptr).ok());
  EXPECT_FALSE(sensorReadiness(nullptr).problem.isEmpty());
  auto r = sensorReadiness(s.get());
  EXPECT_FALSE(r.connected);
  EXPECT_FALSE(r.calibrated);
  EXPECT_FALSE(r.ok());
  EXPECT_TRUE(r.problem.contains("not connected"));
  s->connect();
  r = sensorReadiness(s.get());
  EXPECT_TRUE(r.connected);
  EXPECT_FALSE(r.calibrated);
  EXPECT_FALSE(r.ok());
  EXPECT_TRUE(r.problem.contains("not calibrated"));
  s->setCalibrationJson(R"({"camera":{}})");
  r = sensorReadiness(s.get());
  EXPECT_TRUE(r.connected);
  EXPECT_FALSE(r.calibrated);
  EXPECT_FALSE(r.ok());
  EXPECT_TRUE(r.problem.contains("intrinsic"));
  s->setCalibrationJson(R"({"camera":{},"handEye":{}})");
  r = sensorReadiness(s.get());
  EXPECT_TRUE(r.connected);
  EXPECT_TRUE(r.calibrated);
  ASSERT_TRUE(r.ok());
  EXPECT_TRUE(r.problem.isEmpty());
  s->disconnect();
  EXPECT_FALSE(sensorReadiness(s.get()).ok());
}

TEST(AddModelDialog, ValidatesNameAndWheelData) {
  ModelManager mm;
  mm.add("Wheel_1", WheelData{});
  AddModelDialog dlg(mm);
  auto* ok = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
  auto* name = dlg.findChild<QLineEdit*>("nameEdit");
  auto* err = dlg.findChild<QLabel*>("errorLabel");
  // suggested name
  EXPECT_EQ(name->text(), "Wheel_2");
  EXPECT_TRUE(ok->isEnabled());
  name->setText("wheel_1");
  // duplicate (case-insensitive)
  EXPECT_FALSE(ok->isEnabled());
  EXPECT_FALSE(err->text().isEmpty());
  name->setText("");
  // empty: disabled, but no nagging
  EXPECT_FALSE(ok->isEnabled());
  EXPECT_TRUE(err->text().isEmpty());
  name->setText("Wheel_FrontLeft");
  EXPECT_TRUE(ok->isEnabled());
  EXPECT_EQ(dlg.modelName(), "Wheel_FrontLeft");

  auto* preset = dlg.findChild<QComboBox*>("presetCombo");
  auto* bolts = dlg.findChild<QSpinBox*>("boltCount");
  auto* pcd = dlg.findChild<QDoubleSpinBox*>("pcd");
  const int i120 = preset->findText("5 x 120", Qt::MatchStartsWith);
  EXPECT_GT(i120, 0);
  preset->setCurrentIndex(i120);
  emit preset->activated(i120);
  EXPECT_EQ(bolts->value(), 5);
  EXPECT_EQ(pcd->value(), 120);
  EXPECT_EQ(dlg.wheelData().boltCirclePcdMm, 120);
  pcd->setValue(113);
  EXPECT_EQ(preset->currentIndex(), 0);                            // no longer a preset: "Custom"

  auto* bore = dlg.findChild<QDoubleSpinBox*>("centreBore");
  bore->setValue(140);
  pcd->setValue(100);
  // bolt holes would overlap the bore
  EXPECT_FALSE(ok->isEnabled());
  EXPECT_FALSE(err->text().isEmpty());
  bore->setValue(66.5);
  pcd->setValue(112);
  EXPECT_TRUE(ok->isEnabled());
  EXPECT_TRUE(err->text().isEmpty());
}

// ---- Model tab ----

TEST_F(ModelAppTest, CaptureAndSaveAModel) {
  TestWindow w(cfg);
  auto* nav = w.nav;
  auto* modelTab = w.modelTab;
  auto* detail = modelTab->findChild<ModelDetailPage*>();
  w.addSensor();
  auto sensor = w.sensors().find("Ensenso_1");
  ASSERT_NE(sensor, nullptr);

  nav->setCurrentRow(3);
  EXPECT_EQ(slurp(cfg / "Model.json").find("Wheel_1"), std::string::npos);   // (saved with the sensor, but no model yet)
  acceptDialogLater();                                           // suggested name "Wheel_1"
  modelTab->findChild<QPushButton*>("addModelButton")->click();
  EXPECT_EQ(w.modelManager().models().size(), 1);
  auto model = w.modelManager().find("Wheel_1");
  ASSERT_TRUE(model);
  EXPECT_FALSE(model->hasCapture());
  EXPECT_EQ(model->id, "MDL-0001");
  EXPECT_TRUE(fs::exists(cfg / "Model.json"));
  EXPECT_NE(slurp(cfg / "Model.json").find("Wheel_1"), std::string::npos);

  // tile: name + "Invalid" (red) until the model is captured and saved, then "Valid" (green)
  auto* tile = modelTab->findChild<ItemTile*>();
  ASSERT_TRUE(tile);
  EXPECT_EQ(tile->findChild<QLabel*>("statusText")->text(), "Invalid");
  EXPECT_EQ(tile->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>(), connectionColor(false));

  // open it; the Capture tab needs a sensor that is connected and calibrated
  emit tile->clicked();
  auto* tabs = detail->findChild<QTabWidget*>();
  tabs->setCurrentIndex(1);
  auto* combo = detail->findChild<QComboBox*>("sensorCombo");
  auto* captureBtn = detail->findChild<QPushButton*>("captureButton");
  auto* saveBtn = detail->findChild<QPushButton*>("saveModelButton");
  auto* hint = detail->findChild<QLabel*>("captureHint");
  auto refreshPage = [&] { nav->setCurrentRow(1); nav->setCurrentRow(3); };   // sensor state changes on other pages

  // not valid yet: the sensor can be chosen
  EXPECT_TRUE(combo->isVisible());
  EXPECT_FALSE(detail->findChild<QLabel*>("capturedSensor")->isVisible());
  // the list offers only sensors that can capture: connected AND fully calibrated
  // only "Select sensor..."
  EXPECT_EQ(combo->count(), 1);
  EXPECT_EQ(combo->currentIndex(), 0);
  EXPECT_FALSE(captureBtn->isEnabled());
  EXPECT_TRUE(hint->text().contains("No sensor is connected and calibrated"));
  EXPECT_TRUE(detail->findChild<QLabel*>("connectedDot"));
  EXPECT_TRUE(detail->findChild<QLabel*>("calibratedDot"));

  sensor->connect();                                                       // connected, not calibrated
  refreshPage();
  EXPECT_EQ(combo->count(), 1);
  EXPECT_FALSE(captureBtn->isEnabled());
  sensor->setCalibrationJson(R"({"camera":{}})");                          // only intrinsic
  refreshPage();
  EXPECT_EQ(combo->count(), 1);
  EXPECT_FALSE(captureBtn->isEnabled());
  sensor->disconnect();
  sensor->setCalibrationJson(R"({"camera":{},"handEye":{}})");             // calibrated, not connected
  refreshPage();
  EXPECT_EQ(combo->count(), 1);
  EXPECT_FALSE(captureBtn->isEnabled());
  sensor->connect();                                                       // connected + fully calibrated
  refreshPage();
  EXPECT_EQ(combo->count(), 2);
  EXPECT_EQ(combo->itemText(1), "Ensenso_1");
  combo->setCurrentIndex(1);
  emit combo->activated(1);
  EXPECT_EQ(model->sensorSerial, sensor->serialNumber());                    // the model remembers its sensor
  // ready
  EXPECT_TRUE(captureBtn->isEnabled());
  EXPECT_FALSE(saveBtn->isEnabled());

  sensor->disconnect();                                                    // it leaves the list again
  refreshPage();
  EXPECT_EQ(combo->count(), 1);
  EXPECT_EQ(combo->currentIndex(), 0);
  EXPECT_FALSE(captureBtn->isEnabled());
  sensor->connect();                                                       // and comes back, selected
  refreshPage();
  EXPECT_EQ(combo->count(), 2);
  EXPECT_EQ(combo->currentIndex(), 1);
  EXPECT_TRUE(captureBtn->isEnabled());

  // capture, then save (nothing is stored before "Save Model")
  captureBtn->click();
  EXPECT_TRUE(saveBtn->isEnabled());
  EXPECT_FALSE(model->hasCapture());
  EXPECT_FALSE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
  saveBtn->click();
  EXPECT_TRUE(model->hasCapture());
  EXPECT_GT(model->pointCount, 1000);
  EXPECT_FALSE(model->capturedAt.empty());
  EXPECT_EQ(model->sensorName, "Ensenso_1");
  EXPECT_EQ(model->sensorSerial, "ENS-000001");
  EXPECT_TRUE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
  EXPECT_NE(slurp(cfg / "Model.json").find("\"pointCount\": " + std::to_string(model->pointCount)), std::string::npos);
  EXPECT_FALSE(captureBtn->isEnabled());
  EXPECT_FALSE(saveBtn->isEnabled());
  EXPECT_TRUE(hint->text().contains("captured and saved"));
  // sensor is fixed now
  EXPECT_FALSE(combo->isVisible());
  EXPECT_EQ(detail->findChild<QLabel*>("capturedSensor")->text(), "Ensenso_1 (ENS-000001)");
  EXPECT_TRUE(detail->findChild<QSpinBox*>("boltCount")->isReadOnly());   // wheel data is locked once captured
  flushDeletes();
  EXPECT_EQ(modelTab->findChild<ItemTile*>()->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>(), connectionColor(true));
  EXPECT_EQ(modelTab->findChild<ItemTile*>()->findChild<QLabel*>("statusText")->text(), "Valid");
}

TEST_F(SavedModelTest, ValidModelIsBackAfterARestart) {
  TestWindow w(cfg);
  auto model = w.modelManager().find("Wheel_1");
  ASSERT_TRUE(model);
  EXPECT_TRUE(model->hasCapture());
  EXPECT_EQ(model->sensorSerial, "ENS-000001");
  ModelManager reader;                                            // read the saved cloud like the app does
  reader.setStorageDir(cfg / "Models");
  auto copy = reader.restore(*model);
  auto cloud = copy.ok() ? reader.cloud(copy.model) : nullptr;
  ASSERT_TRUE(cloud);
  EXPECT_EQ(cloud->size(), model->pointCount);


  w.nav->setCurrentRow(3);
  emit w.modelTab->findChild<ItemTile*>()->clicked();
  auto* detail = w.modelTab->findChild<ModelDetailPage*>();
  EXPECT_TRUE(detail->findChild<QPushButton*>("discardButton")->isVisible());      // Properties tab
  detail->findChild<QTabWidget*>()->setCurrentIndex(1);
  // a valid model keeps its sensor: shown, but no sensor can be selected any more
  EXPECT_EQ(detail->findChild<QLabel*>("capturedSensor")->text(), "Ensenso_1 (ENS-000001)");
  EXPECT_TRUE(detail->findChild<QLabel*>("capturedSensor")->isVisible());
  EXPECT_FALSE(detail->findChild<QComboBox*>("sensorCombo")->isVisible());
  EXPECT_FALSE(detail->findChild<QPushButton*>("captureButton")->isVisible());
  EXPECT_FALSE(detail->findChild<QPushButton*>("saveModelButton")->isVisible());
}

TEST_F(SavedModelTest, DiscardingTheCaptureMakesTheModelInvalidAgain) {
  TestWindow w(cfg);
  auto model = w.modelManager().find("Wheel_1");
  w.sensors().find("Ensenso_1")->connect();
  w.nav->setCurrentRow(3);
  auto* detail = w.openCapture();
  auto* tabs = detail->findChild<QTabWidget*>();
  auto* combo = detail->findChild<QComboBox*>("sensorCombo");
  // the sensor is saved with the model
  EXPECT_TRUE(model->hasCapture());
  EXPECT_EQ(model->sensorSerial, "ENS-000001");
  // valid: fixed
  EXPECT_FALSE(combo->isVisible());
  EXPECT_TRUE(detail->findChild<QLabel*>("capturedSensor")->isVisible());

  tabs->setCurrentIndex(0);
  acceptDialogLater();
  detail->findChild<QPushButton*>("discardButton")->click();
  tabs->setCurrentIndex(1);
  EXPECT_FALSE(model->hasCapture());
  EXPECT_FALSE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
  // invalid: choose the sensor
  EXPECT_TRUE(combo->isVisible());
  EXPECT_FALSE(detail->findChild<QLabel*>("capturedSensor")->isVisible());
  EXPECT_TRUE(detail->findChild<QPushButton*>("captureButton")->isVisible());
}

// ---- App tab ----

/// Ready: Wheel_1, Ensenso_1, KUKA_1. Not ready: Wheel_2, Ensenso_2, ABB_1. App_1 is new and its page is open.
class AppTabTest : public SavedModelTest {
 protected:
  void SetUp() override {
    sensors.find("Ensenso_1")->connect();                          // restored sensors start disconnected (the calibration is restored)
    sensors.add("sim_ensenso", "Ensenso_2");                       // disconnected and not calibrated
    w.addModel();                                                  // Wheel_2: not captured
    ASSERT_EQ(w.modelManager().models().size(), 2);
    ASSERT_FALSE(w.modelManager().find("Wheel_2")->hasCapture());
    nav->setCurrentRow(2);
    acceptDialogLater();
    buttonWithText(&w, "Add Interface...")->click();
    kuka = w.commManager().find("KUKA_1");
    ASSERT_NE(kuka, nullptr);
    kuka->setPort(robot.port());
    ASSERT_TRUE(kuka->connect());                                          // only connected interfaces are offered to an App
    const_cast<CommInterfaceManager&>(w.commManager()).add("abb", "ABB_1");   // not connected

    nav->setCurrentRow(4);
    EXPECT_TRUE(!fs::exists(cfg / "Application.json") || slurp(cfg / "Application.json").find("App_1") == std::string::npos);
    acceptDialogLater();
    appTab->findChild<QPushButton*>("addAppButton")->click();
    app = w.applicationManager().find("App_1");
    ASSERT_TRUE(app);
    EXPECT_TRUE(app->zeroMeasurementModelId.empty());
    EXPECT_TRUE(fs::exists(cfg / "Application.json"));

    flushDeletes();
    auto* appTile = appTab->findChild<ItemTile*>();
    // ZeroMeasurement / Sensor / Interface
    ASSERT_TRUE(appTile);
    EXPECT_EQ(appTile->findChildren<QWidget*>("statusLine").size(), 3);
    emit appTile->clicked();
    detail = appTab->findChild<AppDetailPage*>();
    zero = detail->findChild<QComboBox*>("zeroMeasurementCombo");
    sens = detail->findChild<QComboBox*>("sensorCombo");
    iface = detail->findChild<QComboBox*>("interfaceCombo");
  }
  void chooseAll() {
    choose(zero, 1);
    choose(sens, 1);
    choose(iface, 1);
    ASSERT_EQ(app->zeroMeasurementModelId, "MDL-0001");
    ASSERT_EQ(app->sensorName, "Ensenso_1");
    ASSERT_EQ(app->interfaceName, "KUKA_1");
  }
  void reopenPage() { nav->setCurrentRow(3); nav->setCurrentRow(4); }   // the state changes on other pages

  FakePlc robot;
  TestWindow w{cfg};
  SensorManager& sensors = w.sensors();
  QListWidget* nav = w.nav;
  AppTab* appTab = w.appTab;
  std::shared_ptr<ICommInterface> kuka;
  decltype(w.applicationManager().find("")) app;
  AppDetailPage* detail = nullptr;
  QComboBox *zero = nullptr, *sens = nullptr, *iface = nullptr;
};

TEST_F(AppTabTest, AppIdIsEditableAndValidated) {
  auto* idEdit = detail->findChild<QLineEdit*>("appIdEdit");
  auto* idErr = detail->findChild<QLabel*>("idError");
  EXPECT_GE(app->id, 1);
  EXPECT_EQ(idEdit->text(), QString::number(app->id));
  const int original = app->id;
  auto typeId = [&](const QString& t) { idEdit->setText(t); emit idEdit->textEdited(t); };
  for (const char* bad : {"0", "-4", "abc", "2.5", ""}) {
    typeId(bad);
    EXPECT_FALSE(idErr->text().isEmpty());
    emit idEdit->editingFinished();
    EXPECT_EQ(idEdit->text(), QString::number(original));
    EXPECT_EQ(app->id, original);
    EXPECT_TRUE(idErr->text().isEmpty());
  }
  typeId("77");
  EXPECT_TRUE(idErr->text().isEmpty());
  emit idEdit->editingFinished();
  EXPECT_EQ(app->id, 77);
  EXPECT_EQ(idEdit->text(), "77");
  EXPECT_NE(slurp(cfg / "Application.json").find("\"id\": 77"), std::string::npos);
}

TEST_F(AppTabTest, ListShowsTheAppId) {
  auto* appTable = appTab->findChild<QTableWidget*>();
  EXPECT_EQ(appTable->horizontalHeaderItem(4)->text(), "App ID");
  EXPECT_EQ(appTable->item(0, 4)->text(), QString::number(app->id));
}

TEST_F(AppTabTest, OnlyReadyItemsAreOffered) {
  // only captured models (not Wheel_2)
  EXPECT_EQ(zero->count(), 2);
  EXPECT_EQ(zero->itemText(1), "Wheel_1");
  // Ensenso_2 / ABB_1 are not ready: not listed
  EXPECT_EQ(sens->count(), 2);
  EXPECT_EQ(sens->itemText(1), "Ensenso_1");
  EXPECT_EQ(iface->count(), 2);
  EXPECT_EQ(iface->itemText(1), "KUKA_1");
}

TEST_F(AppTabTest, ChoicesAreSavedAndShown) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  EXPECT_NE(slurp(cfg / "Application.json").find("MDL-0001"), std::string::npos);
  EXPECT_TRUE(detail->findChild<QLabel*>("zeroInfo")->text().contains("5 x 112"));
  flushDeletes();
  for (auto* l : appTab->findChild<ItemTile*>()->findChildren<QLabel*>("statusDot"))
    EXPECT_EQ(l->property("dotColor").value<QColor>(), connectionColor(true));        // all three set: green
}

TEST_F(AppTabTest, ResetEmptiesThePreviewUntilTheNextCommand) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  auto* view = detail->findChild<CloudView*>();
  auto send = [&](std::uint8_t state) {
    PlcTelegram c;
    c.state = state;
    robot.send(encode(c));
    return waitFor([&] { return decode(robot.received()).state == state; });
  };
  EXPECT_TRUE(view->hasCloud());
  ASSERT_TRUE(send(kReady));
  EXPECT_TRUE(view->hasCloud());
  ASSERT_TRUE(send(kReset));
  EXPECT_FALSE(view->hasCloud());
  reopenPage();
  EXPECT_FALSE(view->hasCloud());                                 // still empty after visiting another page
  // only the display: the saved model stays
  EXPECT_EQ(app->zeroMeasurementModelId, "MDL-0001");
  EXPECT_TRUE(w.modelManager().find("Wheel_1")->hasCapture());
  EXPECT_TRUE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));

  choose(zero, 1);                                                // choosing a model shows it, the next Reset empties again
  EXPECT_TRUE(view->hasCloud());
  ASSERT_TRUE(send(kReady));
  EXPECT_TRUE(view->hasCloud());
  ASSERT_TRUE(send(kReset));
  EXPECT_FALSE(view->hasCloud());
  choose(iface, 0);                                               // not this App's robot any more
  EXPECT_TRUE(view->hasCloud());
}

TEST_F(AppTabTest, UsedSensorStaysListedWhenItIsNoLongerReady) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  sensors.find("Ensenso_1")->disconnect();
  sensors.add("sim_ensenso", "Ensenso_4");                       // another sensor that is not ready
  reopenPage();
  EXPECT_EQ(sens->count(), 2);
  EXPECT_TRUE(sens->itemText(1).startsWith("Ensenso_1"));
  EXPECT_TRUE(sens->itemText(1).contains("not connected"));
  // the saved choice is still shown and kept
  EXPECT_EQ(sens->currentIndex(), 1);
  EXPECT_EQ(app->sensorName, "Ensenso_1");
  sensors.find("Ensenso_1")->connect();
  reopenPage();
  EXPECT_EQ(sens->itemText(1), "Ensenso_1");
}

TEST_F(AppTabTest, UsedInterfaceStaysListedWhenItIsNoLongerConnected) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  kuka->disconnect();
  reopenPage();
  EXPECT_EQ(iface->count(), 2);
  EXPECT_TRUE(iface->itemText(1).contains("not connected"));
  EXPECT_EQ(iface->currentIndex(), 1);
  EXPECT_EQ(app->interfaceName, "KUKA_1");
  kuka->connect();
  reopenPage();
  EXPECT_EQ(iface->itemText(1), "KUKA_1");
}

TEST_F(AppTabTest, FollowsARenamedSensorAndForgetsADeletedOne) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  EXPECT_TRUE(sensors.rename(sensors.find("Ensenso_1"), "Front Camera").empty());
  emit w.sensorTab->sensorsChanged();
  EXPECT_EQ(app->sensorName, "Front Camera");
  EXPECT_NE(slurp(cfg / "Application.json").find("Front Camera"), std::string::npos);
  EXPECT_TRUE(sensors.remove("Front Camera"));
  emit w.sensorTab->sensorsChanged();
  EXPECT_TRUE(app->sensorName.empty());
  EXPECT_EQ(app->interfaceName, "KUKA_1");
}

TEST_F(AppTabTest, ForgetsADeletedModelAfterTheConfirmation) {
  ASSERT_NO_FATAL_FAILURE(chooseAll());
  nav->setCurrentRow(3);
  clickBack(w.modelTab);
  flushDeletes();
  ItemTile* wheel1 = nullptr;
  for (auto* t : w.modelTab->findChildren<ItemTile*>())
    for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Wheel_1") wheel1 = t;
  ASSERT_NE(wheel1, nullptr);
  acceptDialogLater(QMessageBox::No);
  wheel1->findChild<QToolButton*>("deleteButton")->click();
  // "No": nothing happens
  EXPECT_TRUE(w.modelManager().find("Wheel_1"));
  EXPECT_EQ(app->zeroMeasurementModelId, "MDL-0001");
  acceptDialogLater(QMessageBox::Yes);
  wheel1->findChild<QToolButton*>("deleteButton")->click();
  EXPECT_FALSE(w.modelManager().find("Wheel_1"));
  EXPECT_TRUE(app->zeroMeasurementModelId.empty());
  EXPECT_FALSE(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
  EXPECT_EQ(slurp(cfg / "Application.json").find("MDL-0001"), std::string::npos);
}

// Loading a configuration whose App points at things that no longer exist.
TEST_F(ModelAppTest, DanglingReferencesAndRepeatedIdsAreRepaired) {
  ConfigStore store(root / "Config2");
  ApplicationConfig ac;
  ac.apps = {{"Orphan", "MDL-0042", "Ghost", "Nobody", 4}, {"Fine", "", "", "", 4}};   // the same ID twice
  store.saveApplications(ac);
  SensorManager sm; CommInterfaceManager im; ModelManager mm; ApplicationManager am;
  ConfigBinding binding(store, sm, im, mm, am);
  const auto problems = binding.restore();
  EXPECT_EQ(problems.size(), 4);                                   // model, sensor, interface + the repeated App ID
  auto orphan = am.find("Orphan");
  ASSERT_TRUE(orphan);
  EXPECT_TRUE(orphan->zeroMeasurementModelId.empty());
  EXPECT_TRUE(orphan->sensorName.empty());
  EXPECT_TRUE(orphan->interfaceName.empty());
  ASSERT_NE(am.find("Fine"), nullptr);
  // the second "4" got a new ID
  EXPECT_EQ(orphan->id, 4);
  EXPECT_EQ(am.find("Fine")->id, 5);
  EXPECT_EQ(am.idCounter(), 5);
}
