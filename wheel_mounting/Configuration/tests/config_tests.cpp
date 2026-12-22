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
  CHECK(!store.loadSensors() && !store.loadInterfaces() && !store.loadApp());
  CHECK(store.lastError().empty());

  // First save creates the folder and the file.
  wm::SensorConfig sc;
  sc.sensors = {{"sim_ensenso", "Front Camera", "ENS-000001", R"({"handEye":{"poses":12}})"},
                {"sim_lidar", "Roof Lidar", "LDR-000004", ""}};
  sc.serialCounters = {{"ENS", 3}, {"LDR", 4}};
  CHECK(store.saveSensors(sc));
  CHECK(fs::exists(dir / "Sensor.json"));
  CHECK(!fs::exists(dir / "Sensor.json.tmp"));                 // temp file is gone

  auto rs = store.loadSensors();
  CHECK(rs && rs->sensors.size() == 2);
  CHECK(rs && rs->sensors[0].type == "sim_ensenso" && rs->sensors[0].name == "Front Camera" && rs->sensors[0].serial == "ENS-000001");
  CHECK(rs && rs->sensors[1].serial == "LDR-000004");
  CHECK(rs && rs->sensors[0].calibration == R"({"handEye":{"poses":12}})");   // calibration comes back
  CHECK(rs && rs->sensors[1].calibration.empty());                             // none stays none
  CHECK(slurp(dir / "Sensor.json").find("\"calibration\": {") != std::string::npos);  // stored as an object, not a string
  CHECK(rs && rs->serialCounters.at("ENS") == 3 && rs->serialCounters.at("LDR") == 4);

  CHECK(store.saveInterfaces({{"kuka", "KUKA_1", 54600}, {"plc64", "Main PLC", 1234}}));
  CHECK(fs::exists(dir / "CommunicationInterface.json"));
  auto ri = store.loadInterfaces();
  CHECK(ri && ri->size() == 2 && (*ri)[0].name == "KUKA_1" && (*ri)[0].port == 54600 && (*ri)[1].port == 1234 && (*ri)[1].type == "plc64");

  CHECK(store.saveApp({}));
  CHECK(fs::exists(dir / "App.json"));
  auto ra = store.loadApp();
  CHECK(ra && ra->version == 1 && ra->appName == "WheelMounting");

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
