// GUI tests of the Model tab (capture + save a wheel model) and the App tab (ZeroMeasurement).
#include <unistd.h>

#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "GUI/AddAppDialog.h"
#include "GUI/AddModelDialog.h"
#include "GUI/AppDetailPage.h"
#include "GUI/AppTab.h"
#include "GUI/ConfigBinding.h"
#include "GUI/ItemTile.h"
#include "GUI/MainWindow.h"
#include "GUI/ModelDetailPage.h"
#include "GUI/ModelTab.h"
#include "GUI/SensorImages.h"
#include "GUI/SensorTab.h"
#include "GUI/WheelDataForm.h"

namespace fs = std::filesystem;
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL (model/app) line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static void acceptDialogLater(QMessageBox::StandardButton confirm = QMessageBox::Yes) {
  QTimer::singleShot(0, [confirm] {
    QWidget* w = QApplication::activeModalWidget();
    if (auto* box = qobject_cast<QMessageBox*>(w)) box->button(confirm)->click();
    else if (auto* d = qobject_cast<QDialog*>(w)) d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
  });
}
static QPushButton* buttonWithText(QWidget* parent, const QString& text) {
  for (auto* b : parent->findChildren<QPushButton*>()) if (b->text() == text) return b;
  return nullptr;
}
static std::string slurp(const fs::path& p) { std::ifstream in(p); std::stringstream ss; ss << in.rdbuf(); return ss.str(); }
static void flushDeletes() { QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); }

int modelAppGuiTests() {
  using namespace wm;

  // ---- sensor readiness: connected AND (fully) calibrated ----
  {
    SensorManager sm;
    auto s = sm.add("sim_ensenso", "Ensenso_1").sensor;
    CHECK(!sensorReadiness(nullptr).ok() && !sensorReadiness(nullptr).problem.isEmpty());
    auto r = sensorReadiness(s.get());
    CHECK(!r.connected && !r.calibrated && !r.ok() && r.problem.contains("not connected"));
    s->connect();
    r = sensorReadiness(s.get());
    CHECK(r.connected && !r.calibrated && !r.ok() && r.problem.contains("not calibrated"));
    s->setCalibrationJson(R"({"camera":{}})");
    r = sensorReadiness(s.get());
    CHECK(r.connected && !r.calibrated && !r.ok() && r.problem.contains("intrinsic"));
    s->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    r = sensorReadiness(s.get());
    CHECK(r.connected && r.calibrated && r.ok() && r.problem.isEmpty());
    s->disconnect();
    CHECK(!sensorReadiness(s.get()).ok());
  }

  // ---- Add Model dialog ----
  {
    ModelManager mm;
    mm.add("Wheel_1", WheelData{});
    AddModelDialog dlg(mm);
    auto* ok = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
    auto* name = dlg.findChild<QLineEdit*>("nameEdit");
    auto* err = dlg.findChild<QLabel*>("errorLabel");
    CHECK(name->text() == "Wheel_2" && ok->isEnabled());           // suggested name
    name->setText("wheel_1");
    CHECK(!ok->isEnabled() && !err->text().isEmpty());             // duplicate (case-insensitive)
    name->setText("");
    CHECK(!ok->isEnabled() && err->text().isEmpty());              // empty: disabled, but no nagging
    name->setText("Wheel_FrontLeft");
    CHECK(ok->isEnabled() && dlg.modelName() == "Wheel_FrontLeft");

    auto* preset = dlg.findChild<QComboBox*>("presetCombo");
    auto* bolts = dlg.findChild<QSpinBox*>("boltCount");
    auto* pcd = dlg.findChild<QDoubleSpinBox*>("pcd");
    const int i120 = preset->findText("5 x 120", Qt::MatchStartsWith);
    CHECK(i120 > 0);
    preset->setCurrentIndex(i120);
    emit preset->activated(i120);
    CHECK(bolts->value() == 5 && pcd->value() == 120 && dlg.wheelData().boltCirclePcdMm == 120);
    pcd->setValue(113);
    CHECK(preset->currentIndex() == 0);                            // no longer a preset: "Custom"

    auto* bore = dlg.findChild<QDoubleSpinBox*>("centreBore");
    bore->setValue(140);
    pcd->setValue(100);
    CHECK(!ok->isEnabled() && !err->text().isEmpty());             // bolt holes would overlap the bore
    bore->setValue(66.5);
    pcd->setValue(112);
    CHECK(ok->isEnabled() && err->text().isEmpty());
  }

  // ---- whole workflow through the main window ----
  const fs::path root = fs::temp_directory_path() / ("wm_gui_model_" + std::to_string(::getpid()));
  const fs::path cfg = root / "Config";
  fs::remove_all(root);
  {
    MainWindow w(QString::fromStdString(cfg.string()));
    w.resize(1500, 800);
    w.show();
    auto* nav = w.findChild<QListWidget*>("navigation");
    auto* sensorTab = w.findChild<SensorTab*>();
    auto* modelTab = w.findChild<ModelTab*>();
    auto* appTab = w.findChild<AppTab*>();
    auto* detail = modelTab->findChild<ModelDetailPage*>();
    auto& sensors = const_cast<SensorManager&>(w.sensorManager());

    // add a sensor (Sensor tab) and a model (Model tab)
    nav->setCurrentRow(1);
    acceptDialogLater();
    buttonWithText(&w, "Add Sensor...")->click();
    auto sensor = sensors.find("Ensenso_1");
    CHECK(sensor != nullptr);

    nav->setCurrentRow(3);
    CHECK(slurp(cfg / "Model.json").find("Wheel_1") == std::string::npos);   // (saved with the sensor, but no model yet)
    acceptDialogLater();                                           // suggested name "Wheel_1"
    modelTab->findChild<QPushButton*>("addModelButton")->click();
    CHECK(w.modelManager().models().size() == 1);
    auto model = w.modelManager().find("Wheel_1");
    CHECK(model && !model->hasCapture() && model->id == "MDL-0001");
    CHECK(fs::exists(cfg / "Model.json") && slurp(cfg / "Model.json").find("Wheel_1") != std::string::npos);

    // tile: name + "Captured" line (red)
    auto* tile = modelTab->findChild<ItemTile*>();
    CHECK(tile && tile->findChild<QLabel*>("statusText")->text() == "Captured");
    CHECK(tile->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>() == connectionColor(false));

    // open it; the Capture tab needs a sensor that is connected and calibrated
    emit tile->clicked();
    auto* tabs = detail->findChild<QTabWidget*>();
    tabs->setCurrentIndex(1);
    auto* combo = detail->findChild<QComboBox*>("sensorCombo");
    auto* captureBtn = detail->findChild<QPushButton*>("captureButton");
    auto* saveBtn = detail->findChild<QPushButton*>("saveModelButton");
    auto* hint = detail->findChild<QLabel*>("captureHint");
    auto refreshPage = [&] { nav->setCurrentRow(1); nav->setCurrentRow(3); };   // sensor state changes on other pages

    // the list offers only sensors that can capture: connected AND fully calibrated
    CHECK(combo->count() == 1 && combo->currentIndex() == 0);               // only "Select sensor..."
    CHECK(!captureBtn->isEnabled() && hint->text().contains("No sensor is connected and calibrated"));
    CHECK(detail->findChild<QLabel*>("connectedDot") && detail->findChild<QLabel*>("calibratedDot"));

    sensor->connect();                                                       // connected, not calibrated
    refreshPage();
    CHECK(combo->count() == 1 && !captureBtn->isEnabled());
    sensor->setCalibrationJson(R"({"camera":{}})");                          // only intrinsic
    refreshPage();
    CHECK(combo->count() == 1 && !captureBtn->isEnabled());
    sensor->disconnect();
    sensor->setCalibrationJson(R"({"camera":{},"handEye":{}})");             // calibrated, not connected
    refreshPage();
    CHECK(combo->count() == 1 && !captureBtn->isEnabled());
    sensor->connect();                                                       // connected + fully calibrated
    refreshPage();
    CHECK(combo->count() == 2 && combo->itemText(1) == "Ensenso_1");
    combo->setCurrentIndex(1);
    emit combo->activated(1);
    CHECK(model->sensorSerial == sensor->serialNumber());                    // the model remembers its sensor
    CHECK(captureBtn->isEnabled() && !saveBtn->isEnabled());                 // ready

    sensor->disconnect();                                                    // it leaves the list again
    refreshPage();
    CHECK(combo->count() == 1 && combo->currentIndex() == 0 && !captureBtn->isEnabled());
    sensor->connect();                                                       // and comes back, selected
    refreshPage();
    CHECK(combo->count() == 2 && combo->currentIndex() == 1 && captureBtn->isEnabled());

    // capture, then save (nothing is stored before "Save Model")
    captureBtn->click();
    CHECK(saveBtn->isEnabled() && !model->hasCapture() && !fs::exists(cfg / "Models" / "MDL-0001.pcd"));
    saveBtn->click();
    CHECK(model->hasCapture() && model->pointCount > 1000 && !model->capturedAt.empty());
    CHECK(model->sensorName == "Ensenso_1" && model->sensorSerial == "ENS-000001");
    CHECK(fs::exists(cfg / "Models" / "MDL-0001.pcd"));
    CHECK(slurp(cfg / "Model.json").find("\"pointCount\": " + std::to_string(model->pointCount)) != std::string::npos);
    CHECK(!captureBtn->isEnabled() && !saveBtn->isEnabled() && hint->text().contains("captured and saved"));
    CHECK(detail->findChild<QSpinBox*>("boltCount")->isReadOnly());   // wheel data is locked once captured
    flushDeletes();
    CHECK(modelTab->findChild<ItemTile*>()->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>() == connectionColor(true));
  }

  // ---- "restart": the model, its sensor and its cloud are back; nothing to capture again ----
  {
    MainWindow w(QString::fromStdString(cfg.string()));
    w.resize(1500, 800);
    w.show();
    auto model = w.modelManager().find("Wheel_1");
    CHECK(model && model->hasCapture() && model->sensorSerial == "ENS-000001");
    ModelManager reader;                                            // read the saved cloud like the app does
    reader.setStorageDir(cfg / "Models");
    auto copy = reader.restore(*model);
    auto cloud = copy.ok() ? reader.cloud(copy.model) : nullptr;
    CHECK(cloud && cloud->size() == model->pointCount);

    auto* nav = w.findChild<QListWidget*>("navigation");
    auto* modelTab = w.findChild<ModelTab*>();
    nav->setCurrentRow(3);
    emit modelTab->findChild<ItemTile*>()->clicked();
    auto* detail = modelTab->findChild<ModelDetailPage*>();
    CHECK(detail->findChild<QComboBox*>("sensorCombo")->currentIndex() == 1);            // remembered sensor
    CHECK(!detail->findChild<QPushButton*>("captureButton")->isEnabled());               // already captured
    CHECK(detail->findChild<QPushButton*>("discardButton")->isVisible());
  }

  // ---- Apps: ZeroMeasurement from the captured models, sensor, interface ----
  {
    MainWindow w(QString::fromStdString(cfg.string()));
    w.resize(1500, 800);
    w.show();
    auto* nav = w.findChild<QListWidget*>("navigation");
    auto* modelTab = w.findChild<ModelTab*>();
    auto* appTab = w.findChild<AppTab*>();
    auto* sensorTab = w.findChild<SensorTab*>();
    auto& sensors = const_cast<SensorManager&>(w.sensorManager());

    sensors.find("Ensenso_1")->connect();                          // restored sensors start disconnected: connect (calibration is restored)
    sensors.add("sim_ensenso", "Ensenso_2");                       // disconnected and not calibrated
    nav->setCurrentRow(3);
    acceptDialogLater();
    modelTab->findChild<QPushButton*>("addModelButton")->click();   // Wheel_2: not captured
    CHECK(w.modelManager().models().size() == 2 && !w.modelManager().find("Wheel_2")->hasCapture());
    nav->setCurrentRow(2);
    acceptDialogLater();
    buttonWithText(&w, "Add Interface...")->click();               // KUKA_1
    CHECK(w.commManager().find("KUKA_1") != nullptr);
    w.commManager().find("KUKA_1")->connect();                    // only connected interfaces are offered to an App
    const_cast<CommInterfaceManager&>(w.commManager()).add("abb", "ABB_1");   // not connected

    nav->setCurrentRow(4);
    CHECK(!fs::exists(cfg / "Application.json") || slurp(cfg / "Application.json").find("App_1") == std::string::npos);
    acceptDialogLater();
    appTab->findChild<QPushButton*>("addAppButton")->click();
    auto app = w.applicationManager().find("App_1");
    CHECK(app && app->zeroMeasurementModelId.empty());
    CHECK(fs::exists(cfg / "Application.json"));

    flushDeletes();
    auto* appTile = appTab->findChild<ItemTile*>();
    CHECK(appTile && appTile->findChildren<QWidget*>("statusLine").size() == 3);      // ZeroMeasurement / Sensor / Interface
    emit appTile->clicked();
    auto* detail = appTab->findChild<AppDetailPage*>();
    auto* zero = detail->findChild<QComboBox*>("zeroMeasurementCombo");
    auto* sens = detail->findChild<QComboBox*>("sensorCombo");
    auto* iface = detail->findChild<QComboBox*>("interfaceCombo");
    CHECK(zero->count() == 2 && zero->itemText(1) == "Wheel_1");                       // only captured models (not Wheel_2)
    CHECK(sens->count() == 2 && sens->itemText(1) == "Ensenso_1" && iface->count() == 2 &&
          iface->itemText(1) == "KUKA_1");   // Ensenso_2 / ABB_1 are not ready: not listed

    zero->setCurrentIndex(1); emit zero->activated(1);
    sens->setCurrentIndex(1); emit sens->activated(1);
    iface->setCurrentIndex(1); emit iface->activated(1);
    CHECK(app->zeroMeasurementModelId == "MDL-0001" && app->sensorName == "Ensenso_1" && app->interfaceName == "KUKA_1");
    CHECK(slurp(cfg / "Application.json").find("MDL-0001") != std::string::npos);
    CHECK(detail->findChild<QLabel*>("zeroInfo")->text().contains("5 x 112"));
    flushDeletes();
    for (auto* l : appTab->findChild<ItemTile*>()->findChildren<QLabel*>("statusDot"))
      CHECK(l->property("dotColor").value<QColor>() == connectionColor(true));        // all three set: green

    // a sensor that stops being ready leaves the list, except the one this App already uses (marked)
    sensors.find("Ensenso_1")->disconnect();
    sensors.add("sim_ensenso", "Ensenso_4");                       // another sensor that is not ready
    nav->setCurrentRow(3); nav->setCurrentRow(4);
    CHECK(sens->count() == 2 && sens->itemText(1).startsWith("Ensenso_1") && sens->itemText(1).contains("not connected"));
    CHECK(sens->currentIndex() == 1 && app->sensorName == "Ensenso_1");    // the saved choice is still shown and kept
    sensors.find("Ensenso_1")->connect();
    nav->setCurrentRow(3); nav->setCurrentRow(4);
    CHECK(sens->itemText(1) == "Ensenso_1");

    w.commManager().find("KUKA_1")->disconnect();                  // same for the interface: kept, marked
    nav->setCurrentRow(3); nav->setCurrentRow(4);
    CHECK(iface->count() == 2 && iface->itemText(1).contains("not connected") && iface->currentIndex() == 1 && app->interfaceName == "KUKA_1");
    w.commManager().find("KUKA_1")->connect();
    nav->setCurrentRow(3); nav->setCurrentRow(4);
    CHECK(iface->itemText(1) == "KUKA_1");

    // renamed sensor: the App follows
    CHECK(sensors.rename(sensors.find("Ensenso_1"), "Front Camera").empty());
    emit sensorTab->sensorsChanged();
    CHECK(app->sensorName == "Front Camera" && slurp(cfg / "Application.json").find("Front Camera") != std::string::npos);

    // deleting the model used as ZeroMeasurement: the App forgets it (after the confirmation)
    nav->setCurrentRow(3);
    detail->findChild<QPushButton*>("backButton");   // (no such object name: the detail pages share one back button text)
    for (auto* b : appTab->findChildren<QPushButton*>()) if (b->text().startsWith("< Back")) b->click();
    for (auto* b : modelTab->findChildren<QPushButton*>()) if (b->text().startsWith("< Back")) b->click();
    flushDeletes();
    ItemTile* wheel1 = nullptr;
    for (auto* t : modelTab->findChildren<ItemTile*>())
      for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Wheel_1") wheel1 = t;
    CHECK(wheel1 != nullptr);
    if (wheel1) {
      acceptDialogLater(QMessageBox::No);
      wheel1->findChild<QToolButton*>("deleteButton")->click();
      CHECK(w.modelManager().find("Wheel_1") && app->zeroMeasurementModelId == "MDL-0001");   // "No": nothing happens
      acceptDialogLater(QMessageBox::Yes);
      wheel1->findChild<QToolButton*>("deleteButton")->click();
      CHECK(!w.modelManager().find("Wheel_1") && app->zeroMeasurementModelId.empty());
      CHECK(!fs::exists(cfg / "Models" / "MDL-0001.pcd"));
      CHECK(slurp(cfg / "Application.json").find("MDL-0001") == std::string::npos);
    }

    // deleting the sensor / interface also clears the App's choice
    CHECK(sensors.remove("Front Camera"));
    emit sensorTab->sensorsChanged();
    CHECK(app->sensorName.empty() && app->interfaceName == "KUKA_1");
  }

  // ---- loading a configuration whose App points at things that no longer exist ----
  {
    ConfigStore store(root / "Config2");
    store.saveApplications({{"Orphan", "MDL-0042", "Ghost", "Nobody"}, {"Fine", "", "", ""}});
    SensorManager sm; CommInterfaceManager im; ModelManager mm; ApplicationManager am;
    ConfigBinding binding(store, sm, im, mm, am);
    const auto problems = binding.restore();
    CHECK(problems.size() == 3);                                   // model, sensor, interface: each reported
    auto orphan = am.find("Orphan");
    CHECK(orphan && orphan->zeroMeasurementModelId.empty() && orphan->sensorName.empty() && orphan->interfaceName.empty());
    CHECK(am.find("Fine") != nullptr);
  }

  fs::remove_all(root);
  return failures;
}
