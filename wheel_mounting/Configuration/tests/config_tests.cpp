#include <unistd.h>

#include <cstdio>
#include <filesystem>
#include <fstream>

#include "Configuration/ConfigStore.h"

namespace fs = std::filesystem;
static std::string slurp(const fs::path& p) { std::ifstream in(p); return {std::istreambuf_iterator<char>(in), {}}; }
static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
  const fs::path dir = fs::temp_directory_path() / ("wm_config_test_" + std::to_string(::getpid())) / "Config";
  fs::remove_all(dir.parent_path());
  wm::ConfigStore store(dir);

  // Nothing exists yet: no folder, loads are empty and not an error.
  CHECK(!fs::exists(dir));
  CHECK(!store.loadSensors() && !store.loadInterfaces() && !store.loadApp() && !store.loadModels() && !store.loadApplications());
  CHECK(store.lastError().empty());

  // First save creates the folder and the file.
  wm::SensorConfig sc;
  sc.sensors = {{"sim_ensenso", "Front Camera", "ENS-000001", R"({"handEye":{"poses":12}})", 1},
                {"sim_ensenso", "Roof Camera", "ENS-000004", "", 7}};
  sc.serialCounters = {{"ENS", 4}};
  sc.idCounter = 9;
  CHECK(store.saveSensors(sc));
  CHECK(fs::exists(dir / "Sensor.json"));
  CHECK(!fs::exists(dir / "Sensor.json.tmp"));                 // temp file is gone

  auto rs = store.loadSensors();
  CHECK(rs && rs->sensors.size() == 2);
  CHECK(rs && rs->sensors[0].type == "sim_ensenso" && rs->sensors[0].name == "Front Camera" && rs->sensors[0].serial == "ENS-000001");
  CHECK(rs && rs->sensors[1].serial == "ENS-000004");
  CHECK(rs && rs->sensors[0].calibration == R"({"handEye":{"poses":12}})");   // calibration comes back
  CHECK(rs && rs->sensors[1].calibration.empty());                             // none stays none
  CHECK(slurp(dir / "Sensor.json").find("\"calibration\": {") != std::string::npos);  // stored as an object, not a string
  CHECK(rs && rs->serialCounters.at("ENS") == 4);
  CHECK(rs && rs->sensors[0].sensorId == 1 && rs->sensors[1].sensorId == 7 && rs->idCounter == 9);   // Sensor IDs come back
  {  // zero / negative / non-numeric / missing IDs load as 0 ("none"), the manager then assigns a new one
    { std::ofstream(dir / "Sensor.json") << R"({"idCounter":-3,"sensors":[
        {"type":"sim_ensenso","name":"A","serial":"ENS-000001","id":0},
        {"type":"sim_ensenso","name":"B","serial":"ENS-000002","id":-5},
        {"type":"sim_ensenso","name":"C","serial":"ENS-000003","id":"7"},
        {"type":"sim_ensenso","name":"D","serial":"ENS-000004"}]})"; }
    auto old = store.loadSensors();
    CHECK(old && old->sensors.size() == 4 && old->idCounter == 0);
    for (int i = 0; old && i < 4; ++i) CHECK(old->sensors[i].sensorId == 0);
    CHECK(store.saveSensors(sc));                                // put the good file back
  }

  CHECK(store.saveInterfaces({{"kuka", "KUKA_1", 54600}, {"plc64", "Main PLC", 1234, "192.168.0.10"}}));
  CHECK(fs::exists(dir / "CommunicationInterface.json"));
  auto ri = store.loadInterfaces();
  CHECK(ri && ri->size() == 2 && (*ri)[0].name == "KUKA_1" && (*ri)[0].port == 54600 && (*ri)[1].port == 1234 && (*ri)[1].type == "plc64");
  CHECK(ri && (*ri)[0].host == "127.0.0.1" && (*ri)[1].host == "192.168.0.10");
  { std::ofstream(dir / "CommunicationInterface.json") << R"({"interfaces":[{"type":"abb","name":"Old","port":6510}]})"; }
  CHECK(store.loadInterfaces() && (*store.loadInterfaces())[0].host == "127.0.0.1");   // older file

  CHECK(store.saveApp({}));
  CHECK(fs::exists(dir / "App.json"));
  auto ra = store.loadApp();
  CHECK(ra && ra->version == 1 && ra->appName == "WheelMounting");

  // Models: wheel data, sensor, capture info; clouds live in Models/ (not in the JSON).
  {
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
    CHECK(store.saveModels(mc));
    CHECK(fs::exists(dir / "Model.json") && store.modelsDir() == dir / "Models");
    auto rm = store.loadModels();
    CHECK(rm && rm->models.size() == 2 && rm->idCounter == 3);
    CHECK(rm && rm->models[0].id == "MDL-0001" && rm->models[0].name == "Wheel_FrontLeft" && rm->models[0].rimWidthInch == 7.5);
    CHECK(rm && rm->models[0].boltCount == 5 && rm->models[0].centreBoreMm == 66.5 && rm->models[0].offsetEtMm == 40);
    CHECK(rm && rm->models[0].sensorSerial == "ENS-000001" && rm->models[0].pointCount == 81234 && rm->models[0].capturedAt == "2026-12-22 10:00:00");
    CHECK(rm && rm->models[1].capturedAt.empty() && rm->models[1].pointCount == 0 && rm->models[1].sensorName.empty());
  }

  // Applications
  {
    wm::ApplicationConfig ac;
    ac.apps = {{"Mount_FL", "MDL-0001", "Front Camera", "Main PLC", 2}, {"Empty", "", "", "", 5}};
    ac.idCounter = 6;
    CHECK(store.saveApplications(ac));
    CHECK(fs::exists(dir / "Application.json"));
    auto ra2 = store.loadApplications();
    CHECK(ra2 && ra2->apps.size() == 2 && ra2->apps[0].zeroMeasurementModelId == "MDL-0001" && ra2->apps[0].sensorName == "Front Camera" &&
          ra2->apps[0].interfaceName == "Main PLC");
    CHECK(ra2 && ra2->apps[1].name == "Empty" && ra2->apps[1].zeroMeasurementModelId.empty());
    CHECK(ra2 && ra2->apps[0].id == 2 && ra2->apps[1].id == 5 && ra2->idCounter == 6);                 // App IDs come back
    { std::ofstream(dir / "Application.json") << R"({"applications":[{"name":"X","id":-1},{"name":"Y"},{"name":"Z","id":0}]})"; }
    auto oldApps = store.loadApplications();
    CHECK(oldApps && oldApps->apps.size() == 3 && oldApps->idCounter == 0 &&
          oldApps->apps[0].id == 0 && oldApps->apps[1].id == 0 && oldApps->apps[2].id == 0);          // invalid -> none
    { std::ofstream(dir / "Application.json") << R"({"applications":[{"zeroMeasurementModelId":"x"}]})"; }   // name missing
    CHECK(!store.loadApplications() && !store.lastError().empty() && fs::exists(dir / "Application.json.corrupt"));
    { std::ofstream(dir / "Model.json") << "[1,2"; }
    CHECK(!store.loadModels() && fs::exists(dir / "Model.json.corrupt"));
  }

  // Saving again replaces the content (also an empty list).
  CHECK(store.saveSensors({}));
  CHECK(store.loadSensors() && store.loadSensors()->sensors.empty());

  // Names with unusual characters survive the round trip.
  CHECK(store.saveInterfaces({{"abb", "Zelle \"A\" \\ ü/ö", 6510}}));
  CHECK(store.loadInterfaces() && (*store.loadInterfaces())[0].name == "Zelle \"A\" \\ ü/ö");

  // Corrupt file: load fails with an error, the bad file is kept aside.
  { std::ofstream(dir / "Sensor.json") << "{ this is not json"; }
  CHECK(!store.loadSensors());
  CHECK(!store.lastError().empty());
  CHECK(fs::exists(dir / "Sensor.json.corrupt") && !fs::exists(dir / "Sensor.json"));
  std::printf("error text: %s\n", store.lastError().c_str());

  // Wrong structure is treated the same way.
  { std::ofstream(dir / "CommunicationInterface.json") << R"({"interfaces":[{"type":"kuka"}]})"; }
  CHECK(!store.loadInterfaces() && !store.lastError().empty());

  // Unwritable location reports an error instead of crashing.
  wm::ConfigStore bad("/proc/definitely/not/writable");
  CHECK(!bad.saveApp({}) && !bad.lastError().empty());

  fs::remove_all(dir.parent_path());
  std::printf("%s\n", failures ? "CONFIG TESTS FAILED" : "CONFIG TESTS PASSED");
  return failures ? 1 : 0;
}
