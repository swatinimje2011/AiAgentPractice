#include <cstdio>

#include "Sensor/SensorManager.h"

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::printf("FAIL line %d: %s\n", __LINE__, #cond); ++failures; } } while (0)

int main() {
  wm::SensorManager m;

  auto a = m.add("sim_ensenso", "  Front Camera ");
  CHECK(a.ok());
  CHECK(a.sensor->name() == "Front Camera");          // trimmed
  CHECK(a.sensor->serialNumber() == "ENS-000001");

  auto b = m.add("sim_ensenso", "Rear Camera");
  CHECK(b.ok());
  CHECK(b.sensor->serialNumber() == "ENS-000002");     // unique per type

  auto c = m.add("sim_lidar", "Roof Lidar");
  CHECK(c.ok());
  CHECK(c.sensor->serialNumber() == "LDR-000001");

  CHECK(!m.add("sim_lidar", "Front Camera").ok());     // duplicate name, different type
  CHECK(!m.add("sim_lidar", "front camera").ok());     // case-insensitive
  CHECK(!m.add("sim_lidar", "   ").ok());              // empty
  CHECK(!m.add("sim_lidar", std::string(41, 'x')).ok());
  CHECK(!m.add("no_such_type", "X").ok());
  CHECK(m.sensors().size() == 3);                      // failed adds leave no trace
  CHECK(m.find("rear camera") == b.sensor);

  // Renaming
  CHECK(m.rename(b.sensor, "Rear Camera").empty());                       // own name is fine
  CHECK(m.rename(b.sensor, "rear camera").empty() && b.sensor->name() == "rear camera");  // case only
  CHECK(m.rename(b.sensor, "  Back Camera ").empty() && b.sensor->name() == "Back Camera");
  CHECK(m.find("Rear Camera") == nullptr && m.find("back camera") == b.sensor);
  CHECK(!m.rename(b.sensor, "ROOF lidar").empty() && b.sensor->name() == "Back Camera");  // taken
  CHECK(!m.rename(b.sensor, "").empty() && !m.rename(b.sensor, std::string(41, 'x')).empty());
  CHECK(!m.rename(nullptr, "X").empty());
  CHECK(b.sensor->serialNumber() == "ENS-000002");                        // serial never changes
  CHECK(m.validateName("Back Camera").size() > 0 && m.validateName("Back Camera", b.sensor.get()).empty());
  m.rename(b.sensor, "Rear Camera");                                       // restore for later checks

  // Connected sensors
  CHECK(m.connectedSensors().empty());
  b.sensor->connect();
  CHECK(m.connectedSensors().size() == 1 && m.connectedSensors()[0] == b.sensor);
  b.sensor->disconnect();
  CHECK(m.connectedSensors().empty());

  // Removing
  c.sensor->connect();
  CHECK(m.remove("roof lidar"));                      // case-insensitive, like find()
  CHECK(!c.sensor->isConnected());                    // disconnected on removal
  CHECK(m.find("Roof Lidar") == nullptr && m.sensors().size() == 2);
  CHECK(!m.remove("Roof Lidar"));                     // already gone
  CHECK(m.validateName("Roof Lidar").empty());        // name is free again
  CHECK(m.add("sim_lidar", "Roof Lidar").sensor->serialNumber() == "LDR-000002");  // serial not reused

  // Restoring saved sensors keeps their serials and never reuses a number afterwards
  {
    wm::SensorManager r;
    auto x = r.restore("sim_ensenso", "Old Camera", "ENS-000007");
    CHECK(x.ok() && x.sensor->serialNumber() == "ENS-000007" && x.sensor->name() == "Old Camera");
    CHECK(!r.restore("sim_ensenso", "old camera", "ENS-000008").ok());          // same name rules
    CHECK(!r.restore("bogus", "Y", "X-1").ok());
    CHECK(r.add("sim_ensenso", "Fresh").sensor->serialNumber() == "ENS-000008");  // continues after the highest
    r.setSerialCounters({{"ENS", 20}, {"LDR", 5}});                              // saved counters (a deleted sensor had #20)
    CHECK(r.add("sim_ensenso", "After 20").sensor->serialNumber() == "ENS-000021");
    CHECK(r.add("sim_lidar", "L").sensor->serialNumber() == "LDR-000006");
    r.setSerialCounters({{"ENS", 3}});                                           // never lowers a counter
    CHECK(r.serialCounters().at("ENS") == 21);
  }

  // Calibration support / stored result
  CHECK(a.sensor->supportsCalibration() && !c.sensor->supportsCalibration());   // Ensenso yes, LiDAR no
  CHECK(a.sensor->calibrationJson().empty());
  a.sensor->setCalibrationJson("{\"x\":1}");
  CHECK(a.sensor->calibrationJson() == "{\"x\":1}");

  // Suggested names
  wm::SensorManager n;
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_1");
  CHECK(n.suggestName("sim_lidar") == "LiDAR_1");
  n.add("sim_ensenso", "Ensenso_1");
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_2");
  CHECK(n.suggestName("sim_lidar") == "LiDAR_1");        // independent per type
  n.add("sim_lidar", "ensenso_2");                        // manual name takes the slot
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_3");

  std::printf("%s\n", failures ? "MANAGER TESTS FAILED" : "MANAGER TESTS PASSED");
  return failures ? 1 : 0;
}
