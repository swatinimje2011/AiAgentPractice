#include <unistd.h>

#include <QApplication>
#include <QDialog>
#include <QCoreApplication>
#include <QThread>
#include <QTabWidget>
#include <QComboBox>
#include <QLabel>
#include <QListWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QMessageBox>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QTimer>
#include <QDialogButtonBox>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <sstream>

#include "GUI/AddSensorDialog.h"
#include "Communication/CommInterfaceManager.h"
#include "GUI/AddItemDialog.h"
#include "GUI/MainWindow.h"
#include "GUI/CalibrationWidget.h"
#include "GUI/CaptureWidget.h"
#include "GUI/ConfigBinding.h"
#include "../../Communication/tests/FakePlc.h"
#include "GUI/CommunicationDetailPage.h"
#include "GUI/CommunicationTab.h"
#include "GUI/LiveViewTab.h"
#include "GUI/WorkflowRunner.h"
#include "GUI/SensorDetailPage.h"
#include "GUI/SensorImages.h"
#include "GUI/InterfaceImages.h"
#include "GUI/ItemTile.h"
#include "GUI/SensorTab.h"
#include "Sensor/SensorManager.h"

int workflowGuiTests();   // tests/workflow_gui_tests.cpp
int modelAppGuiTests();   // tests/model_app_tests.cpp
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

// Pump the event loop until cond() or timeout (acquisition runs in another thread).
template <class F>
static bool waitFor(F cond, int ms = 3000) {
  for (int t = 0; t < ms && !cond(); t += 10) {
    QCoreApplication::processEvents(QEventLoop::AllEvents, 10);
    QThread::msleep(10);
  }
  return cond();
}

// Presses OK in whatever modal dialog is open (the Add dialogs prefill a valid default name).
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

static std::string slurp(const std::filesystem::path& p) {
  std::ifstream in(p);
  std::stringstream ss;
  ss << in.rdbuf();
  return ss.str();
}

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  wm::SensorManager m;
  m.add("sim_ensenso", "Front Camera");
  m.add("sim_ensenso", "Ensenso_1");

  wm::AddSensorDialog dlg(m);
  auto* ok = dlg.findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
  auto* name = dlg.findChild<QLineEdit*>();
  auto* types = dlg.findChild<QListWidget*>();

  CHECK(types->count() == 1);        // the Ensenso is the only sensor type
  CHECK(name->text() == "Ensenso_2");  // suggestion (Ensenso_1 is taken)
  CHECK(ok->isEnabled());
  name->setText("");
  CHECK(!ok->isEnabled());           // empty name

  name->setText("Roof Camera");
  CHECK(ok->isEnabled());
  CHECK(dlg.sensorName() == "Roof Camera");

  name->setText("front camera");     // duplicate, case-insensitive
  CHECK(!ok->isEnabled());

  name->setText("Rear Camera");
  types->setCurrentRow(0);
  CHECK(name->text() == "Rear Camera");  // a name the user typed is not overwritten
  CHECK(ok->isEnabled() && dlg.typeId() == "sim_ensenso");

  // ---- Live View lists only connected sensors ----
  wm::SensorManager lm;
  auto s1 = lm.add("sim_ensenso", "Ensenso_1").sensor;
  auto s2 = lm.add("sim_ensenso", "Ensenso_2").sensor;
  {
    wm::CommInterfaceManager li;
    wm::ModelManager lmo;
    wm::ApplicationManager la;
    wm::WorkflowRunner lr(li, la, lmo, lm);
    wm::LiveViewTab live(lm, li, lr);
    auto* listed = live.findChild<QLabel*>("connectedSensors");
    CHECK(listed->text().contains("No sensor connected"));
    s2->connect();
    live.refresh();
    CHECK(listed->text().contains("Ensenso_2") && !listed->text().contains("Ensenso_1"));
    s1->connect();
    live.refresh();
    CHECK(listed->text().contains("Ensenso_2 (ID 2)") && listed->text().contains("Ensenso_1 (ID 1)"));
    CHECK(live.findChild<QLabel*>("scanTitle")->text() == "No scan yet");   // a connected sensor alone shows no 3D data
    lm.rename(s2, "Roof Camera");
    live.refresh();
    CHECK(listed->text().contains("Roof Camera"));
    lm.rename(s2, "Ensenso_2");
    s2->disconnect();
    s1->disconnect();
    live.refresh();
    CHECK(listed->text().contains("No sensor connected"));
  }

  // ---- Detail page Connect/Disconnect button ----
  wm::SensorDetailPage detail(lm);
  int changes = 0;
  QObject::connect(&detail, &wm::SensorDetailPage::connectionChanged, [&] { ++changes; });
  detail.showSensor(s1);
  {  // Sensor ID: shown, editable, validated (whole number >= 1, not used by another sensor)
    auto* idEdit = detail.findChild<QLineEdit*>("sensorIdEdit");
    auto* idErr = detail.findChild<QLabel*>("idError");
    CHECK(idEdit && idEdit->text() == QString::number(s1->sensorId()) && s1->sensorId() >= 1);
    const int original = s1->sensorId();
    int renamedSignals = 0;
    QObject::connect(&detail, &wm::SensorDetailPage::renamed, [&] { ++renamedSignals; });
    auto typeId = [&](const QString& t) { idEdit->setText(t); emit idEdit->textEdited(t); };
    for (const char* bad : {"0", "-4", "abc", "1.5", ""}) {
      typeId(bad);
      CHECK(!idErr->text().isEmpty());                    // reason shown while typing
      emit idEdit->editingFinished();                     // invalid -> reverts
      CHECK(idEdit->text() == QString::number(original) && s1->sensorId() == original && idErr->text().isEmpty());
    }
    CHECK(renamedSignals == 0);
    auto* otherSensor = lm.sensors().size() > 1 ? lm.sensors()[1].get() : nullptr;
    if (otherSensor && otherSensor != s1.get()) {
      typeId(QString::number(otherSensor->sensorId()));
      CHECK(idErr->text().contains("already used"));
      emit idEdit->editingFinished();
      CHECK(s1->sensorId() == original);
    }
    typeId("4242");
    CHECK(idErr->text().isEmpty());
    emit idEdit->editingFinished();                       // valid -> applied
    CHECK(s1->sensorId() == 4242 && idEdit->text() == "4242" && renamedSignals == 1);
    typeId("4242"); emit idEdit->editingFinished();       // same value again: nothing to save
    CHECK(renamedSignals == 1);
  }
  auto* toggle = detail.findChild<QPushButton*>("toggleConnectionButton");
  CHECK(toggle->text() == "Connect" && !s1->isConnected());
  toggle->click();
  CHECK(s1->isConnected() && toggle->text() == "Disconnect" && changes == 1);
  toggle->click();
  CHECK(!s1->isConnected() && toggle->text() == "Connect" && changes == 2);

  // ---- Configuration: files are created on the first add, and restored on the next start ----
  {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("wm_gui_cfg_" + std::to_string(::getpid()));
    const fs::path cfg = root / "Config";
    fs::remove_all(root);

    {
      wm::MainWindow w(QString::fromStdString(cfg.string()));
      CHECK(w.sensorManager().sensors().empty() && w.commManager().interfaces().empty());
      CHECK(!fs::exists(cfg));                                  // nothing added yet -> no Config folder

      acceptDialogLater();                                      // add the suggested sensor "Ensenso_1"
      buttonWithText(&w, "Add Sensor...")->click();
      CHECK(w.sensorManager().sensors().size() == 1);
      CHECK(fs::exists(cfg / "Sensor.json"));                   // the folder and all three files appear
      CHECK(fs::exists(cfg / "CommunicationInterface.json"));
      CHECK(fs::exists(cfg / "App.json"));
      CHECK(slurp(cfg / "Sensor.json").find("Ensenso_1") != std::string::npos);
      CHECK(slurp(cfg / "Sensor.json").find("ENS-000001") != std::string::npos);

      acceptDialogLater();                                      // add the suggested interface "KUKA_1"
      w.findChild<QPushButton*>("addInterfaceButton")->click();
      CHECK(w.commManager().interfaces().size() == 1);
      CHECK(slurp(cfg / "CommunicationInterface.json").find("54600") != std::string::npos);

      // editing the port saves, too
      auto* ctab = w.findChild<wm::CommunicationTab*>();
      ctab->findChild<wm::ItemTile*>()->clicked();
      ctab->findChild<QSpinBox*>("portSpinBox")->setValue(7000);
      CHECK(slurp(cfg / "CommunicationInterface.json").find("7000") != std::string::npos);

      // a second sensor, then delete the first -> serial counter must survive
      acceptDialogLater();
      buttonWithText(&w, "Add Sensor...")->click();             // "Ensenso_2" / ENS-000002
      CHECK(w.sensorManager().sensors().size() == 2);
      w.sensorManager().find("Ensenso_2")->connect();            // connection state is NOT saved
    }

    {
      wm::MainWindow w2(QString::fromStdString(cfg.string()));   // "restart"
      const auto sensors = w2.sensorManager().sensors();
      CHECK(sensors.size() == 2);
      auto s1 = w2.sensorManager().find("Ensenso_1");
      auto s2 = w2.sensorManager().find("Ensenso_2");
      CHECK(s1 && s1->serialNumber() == "ENS-000001" && s1->id() == "sim_ensenso");
      CHECK(s2 && s2->serialNumber() == "ENS-000002");
      CHECK(s1 && s2 && !s1->isConnected() && !s2->isConnected());   // everything starts Disconnected
      auto k = w2.commManager().find("KUKA_1");
      CHECK(k && k->port() == 7000 && k->id() == "kuka" && !k->isConnected());

      // delete Ensenso_2, restart: its serial must not be handed out again
      acceptDialogLater(QMessageBox::Yes);
      for (auto* t : w2.findChild<wm::SensorTab*>()->findChildren<wm::ItemTile*>()) {
        bool isSecond = false;
        for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Ensenso_2") isSecond = true;
        if (isSecond) { t->findChild<QToolButton*>("deleteButton")->click(); break; }
      }
      CHECK(w2.sensorManager().sensors().size() == 1);
    }

    {
      wm::MainWindow w3(QString::fromStdString(cfg.string()));
      CHECK(w3.sensorManager().sensors().size() == 1);
      acceptDialogLater();
      buttonWithText(&w3, "Add Sensor...")->click();
      auto fresh = w3.sensorManager().find("Ensenso_2");
      CHECK(fresh && fresh->serialNumber() == "ENS-000003");     // ENS-000002 is never reused
    }

    // a damaged file does not crash the app: it is set aside and the window starts empty
    { std::ofstream(cfg / "Sensor.json") << "not json"; }
    {
      wm::MainWindow w4(QString::fromStdString(cfg.string()));
      CHECK(w4.sensorManager().sensors().empty());
      CHECK(fs::exists(cfg / "Sensor.json.corrupt"));
      CHECK(w4.commManager().interfaces().size() == 1);          // the other file is still fine
    }
    fs::remove_all(root);
  }

  // ---- Calibration tab: step 1 camera, step 2 hand-eye ----
  {
    wm::SensorManager km;
    auto ens = km.add("sim_ensenso", "Ensenso_1").sensor;
    wm::CalibrationWidget cal;
    int stored = 0;
    QObject::connect(&cal, &wm::CalibrationWidget::calibrationChanged, [&] { ++stored; });
    cal.setSensor(ens);
    auto btn = [&](const char* n) { return cal.findChild<QPushButton*>(n); };
    auto text = [&](const char* n) { return cal.findChild<QLabel*>(n)->text(); };

    for (auto n : {"captureViewButton", "calibrateCameraButton", "capturePoseButton", "calibrateHandEyeButton"})
      CHECK(!btn(n)->isEnabled());                                 // disconnected: nothing works
    CHECK(text("calibrationHint").contains("disconnected"));

    ens->connect();
    cal.updateState();
    CHECK(btn("captureViewButton")->isEnabled());
    CHECK(!btn("calibrateCameraButton")->isEnabled());             // needs 8 views
    CHECK(!btn("capturePoseButton")->isEnabled());                 // hand-eye needs the camera calibrated first
    CHECK(text("cameraResult").contains("not calibrated") && text("handEyeResult").contains("not calibrated"));

    for (int i = 0; i < 7; ++i) btn("captureViewButton")->click();
    CHECK(!btn("calibrateCameraButton")->isEnabled() && text("viewCount").contains("captured: 7"));
    for (int i = 0; i < 9; ++i) btn("captureViewButton")->click(); // 16 views
    CHECK(btn("calibrateCameraButton")->isEnabled());
    CHECK(!cal.findChild<QLabel*>("calibrationImage")->pixmap().isNull());   // the simulated view is shown

    btn("calibrateCameraButton")->click();
    CHECK(text("cameraResult").contains("Camera calibrated") && stored == 1);
    CHECK(ens->calibrationJson().find("\"camera\"") != std::string::npos);  // stored with the sensor
    CHECK(btn("capturePoseButton")->isEnabled());                  // step 2 unlocked
    CHECK(!btn("calibrateHandEyeButton")->isEnabled());

    for (int i = 0; i < 12; ++i) btn("capturePoseButton")->click();
    CHECK(btn("calibrateHandEyeButton")->isEnabled() && text("poseCount").contains("captured: 12"));
    btn("calibrateHandEyeButton")->click();
    CHECK(text("handEyeResult").contains("Hand-eye calibrated") && stored == 2);
    CHECK(ens->calibrationJson().find("\"handEye\"") != std::string::npos);

    btn("captureViewButton")->click();                             // calibrating the camera again ...
    btn("calibrateCameraButton")->click();                         // (17 views) ...
    CHECK(text("handEyeResult").contains("not calibrated"));       // ... makes the old hand-eye result obsolete
    CHECK(text("poseCount").contains("captured: 0"));

    // Recalibrate: asks first, then throws the calibration away and starts over
    ens->connect();
    cal.updateState();
    CHECK(btn("recalibrateButton")->isEnabled() && !ens->calibrationJson().empty());
    const int storedBefore = stored;
    acceptDialogLater(QMessageBox::No);
    btn("recalibrateButton")->click();                             // "No" keeps everything
    CHECK(text("cameraResult").contains("Camera calibrated") && !ens->calibrationJson().empty() && stored == storedBefore);
    acceptDialogLater(QMessageBox::Yes);
    btn("recalibrateButton")->click();                             // "Yes" starts over
    CHECK(text("cameraResult").contains("not calibrated") && text("handEyeResult").contains("not calibrated"));
    CHECK(text("viewCount").contains("captured: 0") && text("poseCount").contains("captured: 0"));
    CHECK(ens->calibrationJson().empty() && stored == storedBefore + 1);   // stored result deleted and saved
    CHECK(!btn("recalibrateButton")->isEnabled());                 // nothing left to discard
    CHECK(!btn("capturePoseButton")->isEnabled() && btn("captureViewButton")->isEnabled());
    for (int i = 0; i < 9; ++i) btn("captureViewButton")->click(); // ... and a new calibration can be made
    btn("calibrateCameraButton")->click();
    CHECK(text("cameraResult").contains("Camera calibrated") && !ens->calibrationJson().empty());

    ens->disconnect();
    cal.updateState();
    CHECK(!btn("captureViewButton")->isEnabled());                 // disconnecting locks it again
    CHECK(text("cameraResult").contains("Camera calibrated"));     // but the stored result is still shown

    // a calibration is saved with the sensor and restored after a restart
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("wm_gui_cal_" + std::to_string(::getpid()));
    wm::ConfigStore store(dir);
    wm::CommInterfaceManager noInterfaces;
    wm::ModelManager noModels;
    wm::ApplicationManager noApps;
    {
      wm::ConfigBinding binding(store, km, noInterfaces, noModels, noApps);
      CHECK(binding.save().empty());
    }
    wm::SensorManager km2;
    {
      wm::ConfigBinding binding(store, km2, noInterfaces, noModels, noApps);
      CHECK(binding.restore().empty());
    }
    auto back = km2.find("Ensenso_1");
    CHECK(back && back->calibrationJson() == ens->calibrationJson());
    wm::CalibrationWidget cal2;
    cal2.setSensor(back);
    CHECK(cal2.findChild<QLabel*>("cameraResult")->text().contains("Camera calibrated"));   // shown right after loading
    fs::remove_all(dir);
  }

  // ---- Window headline follows the selected page ----
  {
    namespace fs = std::filesystem;
    const fs::path root = fs::temp_directory_path() / ("wm_gui_title_" + std::to_string(::getpid()));
    wm::MainWindow w(QString::fromStdString((root / "Config").string()));
    auto* nav = w.findChild<QListWidget*>("navigation");
    CHECK(nav->count() == 5);
    nav->setCurrentRow(0);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - Live View");
    nav->setCurrentRow(1);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - Sensor Setup");
    nav->setCurrentRow(2);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - Communication Interface Setup");
    nav->setCurrentRow(3);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - Model Setup");
    nav->setCurrentRow(4);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - App Setup");
    nav->setCurrentRow(0);
    CHECK(w.windowTitle() == "Automatic Wheel Mounting - Live View");

    // the separator between sidebar and page can be dragged
    w.resize(1500, 650);                                   // room to widen the sidebar
    w.show();
    auto* split = w.findChild<QSplitter*>("mainSplitter");
    CHECK(split && split->count() == 2 && !split->childrenCollapsible());
    const int before = nav->width();
    CHECK(before >= nav->fontMetrics().horizontalAdvance("Communication Interface"));  // text fits at start
    const int usable = split->width() - split->handleWidth();
    split->setSizes({before + 150, usable - before - 150});
    QCoreApplication::processEvents();
    CHECK(nav->width() == before + 150);                  // sidebar widened
    split->setSizes({40, usable - 40});
    QCoreApplication::processEvents();
    CHECK(nav->width() >= 80);                            // but not squeezed away
    CHECK(!fs::exists(root));   // just looking at pages writes no configuration
  }

  // ---- Capture tab: Grab / Scan / Stop ----
  {
    wm::SensorManager cm;
    auto cs = cm.add("sim_ensenso", "Ensenso_1").sensor;
    wm::CaptureWidget cap;
    cap.show();
    cap.setSensor(cs);
    auto* grab = cap.findChild<QPushButton*>("grabButton");
    auto* scan = cap.findChild<QPushButton*>("scanButton");
    auto* stop = cap.findChild<QPushButton*>("stopButton");
    auto* status = cap.findChild<QLabel*>("captureStatus");

    CHECK(!grab->isEnabled() && !scan->isEnabled() && !stop->isEnabled());  // disconnected
    CHECK(status->text().contains("disconnected"));

    cs->connect();
    cap.updateState();
    CHECK(grab->isEnabled() && scan->isEnabled() && !stop->isEnabled());
    CHECK(status->text() == "Ready");                 // stale "disconnected" text is gone

    grab->click();                                    // one frame
    CHECK(waitFor([&] { return status->text().startsWith("Grabbed"); }));
    CHECK(!cap.isScanning());

    scan->click();                                    // continuous
    CHECK(cap.isScanning() && !grab->isEnabled() && !scan->isEnabled() && stop->isEnabled());
    CHECK(waitFor([&] { return status->text().contains("fps"); }));

    stop->click();
    CHECK(!cap.isScanning() && grab->isEnabled() && scan->isEnabled() && !stop->isEnabled());
    CHECK(status->text() == "Stopped");

    scan->click();                                    // hiding the tab stops a running scan
    CHECK(cap.isScanning());
    cap.hide();
    CHECK(!cap.isScanning());

    cap.show();
    scan->click();                                    // disconnecting stops it too
    cs->disconnect();
    cap.updateState();
    CHECK(!cap.isScanning() && !grab->isEnabled() && !scan->isEnabled());
  }

  // ---- Detail page has Properties, Capture and (only if the sensor needs it) Calibration tabs ----
  {
    wm::SensorManager dm;
    wm::SensorDetailPage page(dm);
    page.showSensor(dm.add("sim_ensenso", "Ensenso_1").sensor);
    auto* t = page.findChild<QTabWidget*>();
    CHECK(t->count() == 3 && t->tabText(0) == "Properties" && t->tabText(1) == "Capture" && t->tabText(2) == "Calibration");
    CHECK(t->isTabVisible(2));                         // an Ensenso on the robot needs hand-eye calibration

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
    CHECK(!t->isTabVisible(2));
    page.showSensor(dm.find("Ensenso_1"));
    CHECK(t->isTabVisible(2));
  }

  // ---- Communication Interface tab ----
  {
    wm::CommInterfaceManager im;
    wm::CommunicationTab ctab(im);
    auto* tiles = ctab.findChild<QListWidget*>();
    CHECK(tiles->count() == 0);

    // Add dialog: all 3 types listed, suggested name follows the type, duplicates are refused.
    auto fillDialog = [](const char* name, int typeRow, bool expectOkEnabledForDup) {
      QTimer::singleShot(0, [=] {
        auto* d = qobject_cast<wm::AddItemDialog*>(QApplication::activeModalWidget());
        if (!d) return;
        auto* list = d->findChild<QListWidget*>();
        auto* edit = d->findChild<QLineEdit*>();
        auto* ok = d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok);
        CHECK(list->count() == 3);
        list->setCurrentRow(typeRow);
        if (!expectOkEnabledForDup) {            // a taken name must disable OK
          edit->setText("Main PLC");
          CHECK(!ok->isEnabled());
        }
        edit->setText(name);
        ok->click();
      });
    };

    auto* addBtn = ctab.findChild<QPushButton*>("addInterfaceButton");
    fillDialog("Main PLC", 2, true);
    addBtn->click();
    CHECK(im.interfaces().size() == 1 && im.find("Main PLC")->id() == "plc64");
    CHECK(tiles->count() == 1);

    // dialog suggests KUKA_1 for the KUKA type
    QTimer::singleShot(0, [] {
      auto* d = qobject_cast<wm::AddItemDialog*>(QApplication::activeModalWidget());
      if (!d) return;
      d->findChild<QListWidget*>()->setCurrentRow(0);
      CHECK(d->findChild<QLineEdit*>()->text() == "KUKA_1");
      d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
    });
    addBtn->click();
    fillDialog("ABB Cell", 1, true);
    addBtn->click();
    CHECK(im.interfaces().size() == 3 && im.find("KUKA_1")->id() == "kuka" && im.find("ABB Cell")->id() == "abb");
    CHECK(tiles->count() == 3);

    // clicking a tile opens the overview page with name and port; the port is editable
    {
      auto* cpages = ctab.findChildren<QStackedWidget*>().first();
      CHECK(cpages->currentIndex() == 0);
      ctab.findChildren<wm::ItemTile*>().first()->clicked();   // first tile = Main PLC
      CHECK(cpages->currentIndex() == 1);
      auto* page = ctab.findChild<wm::CommunicationDetailPage*>();
      auto* port = page->findChild<QSpinBox*>("portSpinBox");
      CHECK(port->value() == 2000);
      bool nameShown = false;
      for (auto* l : page->findChildren<QLabel*>()) if (l->text() == "Main PLC") nameShown = true;
      CHECK(nameShown);
      port->setValue(1234);
      CHECK(im.find("Main PLC")->port() == 1234);
      for (auto* b : page->findChildren<QPushButton*>()) if (b->text().contains("Back")) b->click();
      CHECK(cpages->currentIndex() == 0);
      ctab.findChildren<wm::ItemTile*>().first()->clicked();   // reopening shows the stored value
      CHECK(port->value() == 1234);

      // connect / disconnect
      auto* toggle = page->findChild<QPushButton*>("toggleConnectionButton");
      CHECK(toggle->text() == "Connect" && !im.find("Main PLC")->isConnected() && port->isEnabled());
      auto dotImage = [&] {   // colour of the dot in front of "Connected" on the tile
        for (auto* t : ctab.findChildren<wm::ItemTile*>())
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
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      CHECK(message.contains("No PLC / robot answers") && !im.find("Main PLC")->isConnected() && toggle->text() == "Connect");
      CHECK(dotImage() == before && port->isEnabled());
      FakePlc fake;
      port->setValue(fake.port());
      toggle->click();
      CHECK(im.find("Main PLC")->isConnected() && toggle->text() == "Disconnect");
      CHECK(!port->isEnabled());                         // port locked while connected
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      CHECK(dotImage() != before && dotImage() == wm::connectionColor(true));   // tile status dot turned green
      toggle->click();
      CHECK(!im.find("Main PLC")->isConnected() && toggle->text() == "Connect" && port->isEnabled());
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
      CHECK(dotImage() == before);
      port->setValue(1234);

      // name is editable and validated
      auto* nameEdit = page->findChild<QLineEdit*>("nameEdit");
      auto* nameErr = page->findChild<QLabel*>("nameError");
      CHECK(nameEdit->text() == "Main PLC" && nameErr->text().isEmpty());
      auto typeName = [&](const QString& t) { nameEdit->setText(t); emit nameEdit->textEdited(t); };
      typeName("abb cell");                              // taken by another interface (case-insensitive)
      CHECK(!nameErr->text().isEmpty());
      emit nameEdit->editingFinished();                  // invalid -> reverts, nothing changed
      CHECK(nameEdit->text() == "Main PLC" && nameErr->text().isEmpty() && im.find("Main PLC"));
      typeName("");                                      // empty
      CHECK(!nameErr->text().isEmpty());
      emit nameEdit->editingFinished();
      CHECK(im.find("Main PLC") != nullptr);
      typeName("main plc");                              // own name (other case) is allowed
      CHECK(nameErr->text().isEmpty());
      typeName("Control PLC");
      CHECK(nameErr->text().isEmpty());
      emit nameEdit->editingFinished();                  // valid -> applied
      CHECK(im.find("Main PLC") == nullptr && im.find("Control PLC") && im.find("Control PLC")->port() == 1234);
      QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);  // old tiles are gone
      bool tileRenamed = false;
      for (auto* t : ctab.findChildren<wm::ItemTile*>())
        for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Control PLC") tileRenamed = true;
      CHECK(tileRenamed);                                // the tile shows the new name
      for (auto* b : page->findChildren<QPushButton*>()) if (b->text().contains("Back")) b->click();
    }

    // each tile shows the name and "Connected" with a dot; trash deletes after confirmation
    auto* tile = ctab.findChild<wm::ItemTile*>();
    QStringList texts;
    for (auto* l : tile->findChildren<QLabel*>()) if (!l->text().isEmpty()) texts << l->text();
    CHECK(texts.size() == 2 && texts[1] == "Connected");

    auto answer = [](QMessageBox::StandardButton b) {
      QTimer::singleShot(0, [b] {
        if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) box->button(b)->click();
      });
    };
    answer(QMessageBox::No);
    tile->findChild<QToolButton*>("deleteButton")->click();
    CHECK(im.interfaces().size() == 3);
    answer(QMessageBox::Yes);
    ctab.findChildren<wm::ItemTile*>().first()->findChild<QToolButton*>("deleteButton")->click();
    CHECK(im.interfaces().size() == 2 && tiles->count() == 2);
  }

  // ---- Sensor pictures ----
  CHECK(!wm::sensorImage("sim_ensenso", 64).isNull());
  CHECK(!wm::interfaceImage("kuka", 64).isNull() && !wm::interfaceImage("abb", 64).isNull() && !wm::interfaceImage("plc64", 64).isNull());
  CHECK(wm::interfaceImage("kuka", 64).toImage() != wm::interfaceImage("abb", 64).toImage());
  CHECK(types->item(0)->icon().isNull() == false);  // dialog shows a picture per type

  // ---- Renaming a sensor ----
  {
    wm::SensorManager rm;
    auto r1 = rm.add("sim_ensenso", "Ensenso_1").sensor;
    auto r2 = rm.add("sim_ensenso", "Ensenso_2").sensor;
    r2->connect();
    r1->connect();
    rm.rename(r2, "Roof Camera");

    // Detail page: validated, editable name
    wm::SensorDetailPage page(rm);
    page.showSensor(r1);
    auto* edit = page.findChild<QLineEdit*>("nameEdit");
    auto* err = page.findChild<QLabel*>("nameError");
    int renames = 0;
    QObject::connect(&page, &wm::SensorDetailPage::renamed, [&] { ++renames; });
    CHECK(edit->text() == "Ensenso_1" && err->text().isEmpty());
    auto typeName = [&](const QString& t) { edit->setText(t); emit edit->textEdited(t); };

    typeName("roof CAMERA");                          // taken (case-insensitive)
    CHECK(!err->text().isEmpty());
    emit edit->editingFinished();
    CHECK(edit->text() == "Ensenso_1" && err->text().isEmpty() && renames == 0);   // reverted
    typeName("");
    CHECK(!err->text().isEmpty());
    emit edit->editingFinished();
    CHECK(r1->name() == "Ensenso_1" && renames == 0);
    typeName("ensenso_1");                           // own name, other case: allowed
    CHECK(err->text().isEmpty());
    typeName("  Front Camera ");
    CHECK(err->text().isEmpty());
    emit edit->editingFinished();                    // applied and trimmed
    CHECK(r1->name() == "Front Camera" && edit->text() == "Front Camera" && renames == 1);
    CHECK(r1->serialNumber() == "ENS-000001");       // serial stays

    // Sensor tab: the tile shows the new name after a rename
    wm::SensorTab rtab(rm);
    auto* rpages = rtab.findChildren<QStackedWidget*>().first();
    rtab.findChild<wm::ItemTile*>()->clicked();
    CHECK(rpages->currentIndex() == 1);
    auto* tabEdit = rtab.findChild<QLineEdit*>("nameEdit");
    tabEdit->setText("Left Camera");
    emit tabEdit->textEdited("Left Camera");
    emit tabEdit->editingFinished();
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    bool tileShowsNew = false;
    for (auto* t : rtab.findChildren<wm::ItemTile*>())
      for (auto* l : t->findChildren<QLabel*>()) if (l->text() == "Left Camera") tileShowsNew = true;
    CHECK(tileShowsNew);
    CHECK(rm.find("Left Camera") == r1 && rm.find("Front Camera") == nullptr);
  }

  // ---- Sensor tab ----
  wm::SensorManager tm;
  tm.add("sim_ensenso", "Ensenso_1");
  wm::SensorTab tab(tm);
  auto* pages = tab.findChildren<QStackedWidget*>().first();  // outer overview/detail stack
  auto* tiles = tab.findChild<QListWidget*>();
  auto* table = tab.findChild<QTableWidget*>();
  CHECK(pages->currentIndex() == 0);
  CHECK(tiles->count() == 1 && table->rowCount() == 1);

  // a tile shows the sensor name, then "Connected" and "Calibrated" (each with a coloured dot)
  auto* tile = tab.findChild<wm::ItemTile*>();
  QStringList texts;
  for (auto* l : tile->findChildren<QLabel*>()) if (!l->text().isEmpty()) texts << l->text();
  CHECK(texts == QStringList({"Ensenso_1", "Connected", "Calibrated"}));

  auto backToOverview = [&] {
    for (auto* b : tab.findChildren<QPushButton*>())
      if (b->text().contains("Back")) b->click();
  };

  emit tile->clicked();
  CHECK(pages->currentIndex() == 1);                 // detail page shown
  CHECK(tab.findChild<QPushButton*>("deleteButton") == nullptr);  // no delete button there
  backToOverview();
  CHECK(pages->currentIndex() == 0);
  emit table->cellClicked(0, 0);                     // list view rows open it too
  CHECK(pages->currentIndex() == 1);

  // calibration status: red / yellow / green, shown as a dot and in the list view
  {
    using wm::CalibrationLevel;
    CHECK(wm::calibrationColor(CalibrationLevel::None) != wm::calibrationColor(CalibrationLevel::IntrinsicOnly));
    CHECK(wm::calibrationColor(CalibrationLevel::IntrinsicOnly) != wm::calibrationColor(CalibrationLevel::Full));
    CHECK(wm::calibrationColor(CalibrationLevel::None) == QColor(220, 53, 69));
    CHECK(wm::calibrationColor(CalibrationLevel::IntrinsicOnly) == QColor(241, 196, 15));
    CHECK(wm::calibrationColor(CalibrationLevel::Full) == QColor(46, 204, 113));
    CHECK(wm::connectionColor(true) == QColor(46, 204, 113) && wm::connectionColor(false) == QColor(220, 53, 69));

    // tile: two lines below the name, "Connected" and "Calibrated", each with a dot in the state's colour
    auto statusLines = [&](wm::ItemTile* tile) {
      QList<QPair<QString, QColor>> out;
      for (auto* line : tile->findChildren<QWidget*>("statusLine"))
        out.append({line->findChild<QLabel*>("statusText")->text(), line->findChild<QLabel*>("statusDot")->property("dotColor").value<QColor>()});
      return out;
    };
    auto* ensTile = tab.findChild<wm::ItemTile*>();
    auto lines = statusLines(ensTile);
    CHECK(lines.size() == 2 && lines[0].first == "Connected" && lines[1].first == "Calibrated");
    CHECK(lines[0].second == wm::connectionColor(false) && lines[1].second == wm::calibrationColor(CalibrationLevel::None));

    auto ens = tm.find("Ensenso_1");
    CHECK(table->item(0, 4)->text() == "Not calibrated");
    ens->setCalibrationJson(R"({"camera":{}})");
    emit table->cellClicked(0, 0); backToOverview();   // going back to the overview refreshes it
    CHECK(table->item(0, 4)->text() == "Only intrinsic calibrated");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(statusLines(tab.findChild<wm::ItemTile*>())[1].second == QColor(241, 196, 15));
    ens->setCalibrationJson(R"({"camera":{},"handEye":{}})");
    emit table->cellClicked(0, 0); backToOverview();   // going back to the overview refreshes it
    CHECK(table->item(0, 4)->text() == "Fully calibrated");
    QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    CHECK(statusLines(tab.findChild<wm::ItemTile*>())[1].second == QColor(46, 204, 113));
    ens->setCalibrationJson("");
    emit table->cellClicked(0, 0); backToOverview();   // going back to the overview refreshes it
    CHECK(table->item(0, 4)->text() == "Not calibrated");
  }
  emit table->cellClicked(0, 0);                     // open the detail page again

  // connecting in the detail page updates the overview status
  tab.findChild<QPushButton*>("toggleConnectionButton")->click();
  CHECK(tm.find("Ensenso_1")->isConnected());
  CHECK(table->item(0, 3)->text() == "Connected");
  backToOverview();

  // trash icon: answering "No" keeps the sensor, "Yes" removes it
  auto answer = [](QMessageBox::StandardButton b) {
    QTimer::singleShot(0, [b] {
      if (auto* box = qobject_cast<QMessageBox*>(QApplication::activeModalWidget())) box->button(b)->click();
    });
  };
  auto victim = tm.find("Ensenso_1");
  QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);   // old tiles are gone
  tile = tab.findChild<wm::ItemTile*>();
  answer(QMessageBox::No);
  tile->findChild<QToolButton*>("deleteButton")->click();
  CHECK(tm.sensors().size() == 1 && victim->isConnected());
  answer(QMessageBox::Yes);
  tab.findChild<wm::ItemTile*>()->findChild<QToolButton*>("deleteButton")->click();
  CHECK(tm.sensors().empty() && !victim->isConnected());
  CHECK(pages->currentIndex() == 0 && tiles->count() == 0 && table->rowCount() == 0);

  // list view has a trash button per row, too
  tm.add("sim_ensenso", "Ensenso_1");
  wm::SensorTab tab2(tm);
  auto* table2 = tab2.findChild<QTableWidget*>();
  answer(QMessageBox::Yes);
    auto* rowTrash = qobject_cast<QToolButton*>(table2->cellWidget(0, 6));
  CHECK(rowTrash != nullptr);
  rowTrash->click();
  CHECK(tm.sensors().empty() && table2->rowCount() == 0);

  failures += modelAppGuiTests();
  failures += workflowGuiTests();
  std::printf("%s\n", failures ? "GUI TESTS FAILED" : "GUI TESTS PASSED");
  return failures ? 1 : 0;
}
