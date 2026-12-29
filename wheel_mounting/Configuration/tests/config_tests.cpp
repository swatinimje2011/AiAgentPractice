#include <gtest/gtest.h>
#include <unistd.h>

#include <filesystem>
#include <fstream>

#include "Configuration/ConfigStore.h"

namespace fs = std::filesystem;
static std::string slurp(const fs::path& p) { std::ifstream in(p); return {std::istreambuf_iterator<char>(in), {}}; }

/// A ConfigStore in a temporary folder that does not exist yet.
class ConfigStoreTest : public ::testing::Test {
 protected:
  void SetUp() override { fs::remove_all(dir.parent_path()); }
  void TearDown() override { fs::remove_all(dir.parent_path()); }
  void write(const char* file, const char* text) {
    fs::create_directories(dir);
    std::ofstream(dir / file) << text;
  }

  const fs::path dir = fs::temp_directory_path() / ("wm_config_test_" + std::to_string(::getpid())) / "Config";
  wm::ConfigStore store{dir};
};

TEST_F(ConfigStoreTest, NothingStoredYetIsNotAnError) {
  EXPECT_FALSE(fs::exists(dir));
  EXPECT_FALSE(store.loadSensors());
  EXPECT_FALSE(store.loadInterfaces());
  EXPECT_FALSE(store.loadApp());
  EXPECT_FALSE(store.loadModels());
  EXPECT_FALSE(store.loadApplications());
  EXPECT_TRUE(store.lastError().empty());
}

TEST_F(ConfigStoreTest, SensorsRoundTrip) {
  wm::SensorConfig sc;
  sc.sensors = {{"sim_ensenso", "Front Camera", "ENS-000001", R"({"handEye":{"poses":12}})", 1},
                {"sim_ensenso", "Roof Camera", "ENS-000004", "", 7}};
  sc.serialCounters = {{"ENS", 4}};
  sc.idCounter = 9;
  EXPECT_TRUE(store.saveSensors(sc));
  EXPECT_TRUE(fs::exists(dir / "Sensor.json"));
  EXPECT_FALSE(fs::exists(dir / "Sensor.json.tmp"));                 // temp file is gone

  auto rs = store.loadSensors();
  ASSERT_TRUE(rs);
  ASSERT_EQ(rs->sensors.size(), 2);
  ASSERT_TRUE(rs);
  EXPECT_EQ(rs->sensors[0].type, "sim_ensenso");
  EXPECT_EQ(rs->sensors[0].name, "Front Camera");
  EXPECT_EQ(rs->sensors[0].serial, "ENS-000001");
  ASSERT_TRUE(rs);
  EXPECT_EQ(rs->sensors[1].serial, "ENS-000004");
  // calibration comes back
  ASSERT_TRUE(rs);
  EXPECT_EQ(rs->sensors[0].calibration, R"({"handEye":{"poses":12}})");
  // none stays none
  ASSERT_TRUE(rs);
  EXPECT_TRUE(rs->sensors[1].calibration.empty());
  EXPECT_NE(slurp(dir / "Sensor.json").find("\"calibration\": {"), std::string::npos);  // stored as an object, not a string
  ASSERT_TRUE(rs);
  EXPECT_EQ(rs->serialCounters.at("ENS"), 4);
  // Sensor IDs come back
  ASSERT_TRUE(rs);
  EXPECT_EQ(rs->sensors[0].sensorId, 1);
  EXPECT_EQ(rs->sensors[1].sensorId, 7);
  EXPECT_EQ(rs->idCounter, 9);
}

TEST_F(ConfigStoreTest, InvalidSensorIdsLoadAsNone) {   // the manager then assigns a new one
  write("Sensor.json", R"({"idCounter":-3,"sensors":[
        {"type":"sim_ensenso","name":"A","serial":"ENS-000001","id":0},
        {"type":"sim_ensenso","name":"B","serial":"ENS-000002","id":-5},
        {"type":"sim_ensenso","name":"C","serial":"ENS-000003","id":"7"},
        {"type":"sim_ensenso","name":"D","serial":"ENS-000004"}]})");
  auto old = store.loadSensors();
  ASSERT_TRUE(old);
  ASSERT_EQ(old->sensors.size(), 4);
  ASSERT_EQ(old->idCounter, 0);
  for (int i = 0; old && i < 4; ++i) EXPECT_EQ(old->sensors[i].sensorId, 0);
}

TEST_F(ConfigStoreTest, SavingAgainReplacesTheContent) {
  wm::SensorConfig sc;
  sc.sensors = {{"sim_ensenso", "Front Camera", "ENS-000001", "", 1}};
  EXPECT_TRUE(store.saveSensors(sc));
  EXPECT_TRUE(store.saveSensors({}));
  EXPECT_TRUE(store.loadSensors());
  EXPECT_TRUE(store.loadSensors()->sensors.empty());
}

TEST_F(ConfigStoreTest, InterfacesRoundTrip) {
  EXPECT_TRUE(store.saveInterfaces({{"kuka", "KUKA_1", 54600}, {"plc64", "Main PLC", 1234, "192.168.0.10"}}));
  EXPECT_TRUE(fs::exists(dir / "CommunicationInterface.json"));
  auto ri = store.loadInterfaces();
  ASSERT_TRUE(ri);
  ASSERT_EQ(ri->size(), 2);
  ASSERT_EQ((*ri)[0].name, "KUKA_1");
  ASSERT_EQ((*ri)[0].port, 54600);
  ASSERT_EQ((*ri)[1].port, 1234);
  ASSERT_EQ((*ri)[1].type, "plc64");
  EXPECT_TRUE(ri);
  EXPECT_EQ((*ri)[0].host, "127.0.0.1");
  EXPECT_EQ((*ri)[1].host, "192.168.0.10");
}

TEST_F(ConfigStoreTest, OlderInterfaceFileWithoutHostUsesThisComputer) {
  write("CommunicationInterface.json", R"({"interfaces":[{"type":"abb","name":"Old","port":6510}]})");
  ASSERT_TRUE(store.loadInterfaces());
  EXPECT_EQ((*store.loadInterfaces())[0].host, "127.0.0.1");
}

TEST_F(ConfigStoreTest, UnusualCharactersInNamesSurvive) {
  EXPECT_TRUE(store.saveInterfaces({{"abb", "Zelle \"A\" \\ ü/ö", 6510}}));
  ASSERT_TRUE(store.loadInterfaces());
  EXPECT_EQ((*store.loadInterfaces())[0].name, "Zelle \"A\" \\ ü/ö");
}

TEST_F(ConfigStoreTest, AppSettingsRoundTrip) {
  EXPECT_TRUE(store.saveApp({}));
  EXPECT_TRUE(fs::exists(dir / "App.json"));
  auto ra = store.loadApp();
  ASSERT_TRUE(ra);
  EXPECT_EQ(ra->version, 1);
  EXPECT_EQ(ra->appName, "WheelMounting");
}

// Wheel data, sensor, capture info; the clouds live in Models/ (not in the JSON).
TEST_F(ConfigStoreTest, ModelsRoundTrip) {
  wm::ModelConfig mc;
  wm::ModelRecord m;
  m.id = "MDL-0001"; m.name = "Wheel_FrontLeft";
  m.rimDiameterInch = 17; m.rimWidthInch = 7.5; m.boltCount = 5; m.boltCirclePcdMm = 112; m.boltHoleDiameterMm = 17;
  m.centreBoreMm = 66.5; m.offsetEtMm = 40;
  m.sensorName = "Front Camera"; m.sensorSerial = "ENS-000001"; m.capturedAt = "2026-12-22 10:00:00"; m.pointCount = 81234;
  wm::ModelRecord n = m;
  n.id = "MDL-0003"; n.name = "Wheel_Rear"; n.sensorName.clear(); n.sensorSerial.clear(); n.capturedAt.clear(); n.pointCount = 0;
  mc.models = {m, n};
  mc.idCounter = 3;
  EXPECT_TRUE(store.saveModels(mc));
  EXPECT_TRUE(fs::exists(dir / "Model.json"));
  EXPECT_EQ(store.modelsDir(), dir / "Models");
  auto rm = store.loadModels();
  ASSERT_TRUE(rm);
  ASSERT_EQ(rm->models.size(), 2);
  ASSERT_EQ(rm->idCounter, 3);
  ASSERT_TRUE(rm);
  EXPECT_EQ(rm->models[0].id, "MDL-0001");
  EXPECT_EQ(rm->models[0].name, "Wheel_FrontLeft");
  EXPECT_EQ(rm->models[0].rimWidthInch, 7.5);
  ASSERT_TRUE(rm);
  EXPECT_EQ(rm->models[0].boltCount, 5);
  EXPECT_EQ(rm->models[0].centreBoreMm, 66.5);
  EXPECT_EQ(rm->models[0].offsetEtMm, 40);
  ASSERT_TRUE(rm);
  EXPECT_EQ(rm->models[0].sensorSerial, "ENS-000001");
  EXPECT_EQ(rm->models[0].pointCount, 81234);
  EXPECT_EQ(rm->models[0].capturedAt, "2026-12-22 10:00:00");
  ASSERT_TRUE(rm);
  EXPECT_TRUE(rm->models[1].capturedAt.empty());
  EXPECT_EQ(rm->models[1].pointCount, 0);
  EXPECT_TRUE(rm->models[1].sensorName.empty());
}

TEST_F(ConfigStoreTest, ApplicationsRoundTrip) {
  wm::ApplicationConfig ac;
  ac.apps = {{"Mount_FL", "MDL-0001", "Front Camera", "Main PLC", 2}, {"Empty", "", "", "", 5}};
  ac.idCounter = 6;
  EXPECT_TRUE(store.saveApplications(ac));
  EXPECT_TRUE(fs::exists(dir / "Application.json"));
  auto ra2 = store.loadApplications();
  ASSERT_TRUE(ra2);
  ASSERT_EQ(ra2->apps.size(), 2);
  EXPECT_EQ(ra2->apps[0].zeroMeasurementModelId, "MDL-0001");
  EXPECT_EQ(ra2->apps[0].sensorName, "Front Camera");
  EXPECT_EQ(ra2->apps[0].interfaceName, "Main PLC");
  ASSERT_TRUE(ra2);
  EXPECT_EQ(ra2->apps[1].name, "Empty");
  EXPECT_TRUE(ra2->apps[1].zeroMeasurementModelId.empty());
  // App IDs come back
  ASSERT_TRUE(ra2);
  EXPECT_EQ(ra2->apps[0].id, 2);
  EXPECT_EQ(ra2->apps[1].id, 5);
  EXPECT_EQ(ra2->idCounter, 6);
}

TEST_F(ConfigStoreTest, InvalidAppIdsLoadAsNone) {
  write("Application.json", R"({"applications":[{"name":"X","id":-1},{"name":"Y"},{"name":"Z","id":0}]})");
  auto oldApps = store.loadApplications();
  ASSERT_TRUE(oldApps);
  ASSERT_EQ(oldApps->apps.size(), 3);
  ASSERT_EQ(oldApps->idCounter, 0);
  EXPECT_EQ(oldApps->apps[0].id, 0);
  EXPECT_EQ(oldApps->apps[1].id, 0);
  EXPECT_EQ(oldApps->apps[2].id, 0);
}

TEST_F(ConfigStoreTest, StartWithPlcSimulatorIsSavedAndOffInOlderFiles) {
  wm::AppConfig c;
  c.startWithPlcSimulator = true;
  EXPECT_TRUE(store.saveApp(c));
  auto loaded = store.loadApp();
  ASSERT_TRUE(loaded);
  EXPECT_TRUE(loaded->startWithPlcSimulator);
  write("App.json", R"({"appName":"WheelMounting","version":1})");
  loaded = store.loadApp();
  ASSERT_TRUE(loaded);
  EXPECT_FALSE(loaded->startWithPlcSimulator);
}

// Damaged files: loading fails with an error, the bad file is kept aside.
TEST_F(ConfigStoreTest, CorruptFilesAreSetAside) {
  write("Sensor.json", "{ this is not json");
  EXPECT_FALSE(store.loadSensors());
  EXPECT_FALSE(store.lastError().empty());
  EXPECT_TRUE(fs::exists(dir / "Sensor.json.corrupt"));
  EXPECT_FALSE(fs::exists(dir / "Sensor.json"));
  write("Model.json", "[1,2");
  EXPECT_FALSE(store.loadModels());
  EXPECT_TRUE(fs::exists(dir / "Model.json.corrupt"));
}

TEST_F(ConfigStoreTest, WrongStructureIsTreatedAsCorrupt) {
  write("CommunicationInterface.json", R"({"interfaces":[{"type":"kuka"}]})");
  EXPECT_FALSE(store.loadInterfaces());
  EXPECT_FALSE(store.lastError().empty());
}

TEST_F(ConfigStoreTest, AppWithoutNameIsTreatedAsCorrupt) {
  write("Application.json", R"({"applications":[{"zeroMeasurementModelId":"x"}]})");
  EXPECT_FALSE(store.loadApplications());
  EXPECT_FALSE(store.lastError().empty());
  EXPECT_TRUE(fs::exists(dir / "Application.json.corrupt"));
}

TEST(ConfigStore, UnwritableLocationReportsAnError) {
  wm::ConfigStore bad("/proc/definitely/not/writable");
  EXPECT_FALSE(bad.saveApp({}));
  EXPECT_FALSE(bad.lastError().empty());
}
