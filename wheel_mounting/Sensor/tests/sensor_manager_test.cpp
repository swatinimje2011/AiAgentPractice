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

  auto c = m.add("sim_ensenso", "Roof Camera");
  CHECK(c.ok());
  CHECK(c.sensor->serialNumber() == "ENS-000003");

  CHECK(!m.add("sim_ensenso", "Front Camera").ok());   // duplicate name
  CHECK(!m.add("sim_ensenso", "front camera").ok());   // case-insensitive
  CHECK(!m.add("sim_ensenso", "   ").ok());            // empty
  CHECK(!m.add("sim_ensenso", std::string(41, 'x')).ok());
  CHECK(!m.add("no_such_type", "X").ok());
  CHECK(!m.add("sim_lidar", "Roof Lidar").ok());       // the LiDAR no longer exists
  CHECK(m.sensors().size() == 3);                      // failed adds leave no trace
  CHECK(m.find("rear camera") == b.sensor);

  // Renaming
  CHECK(m.rename(b.sensor, "Rear Camera").empty());                       // own name is fine
  CHECK(m.rename(b.sensor, "rear camera").empty() && b.sensor->name() == "rear camera");  // case only
  CHECK(m.rename(b.sensor, "  Back Camera ").empty() && b.sensor->name() == "Back Camera");
  CHECK(m.find("Rear Camera") == nullptr && m.find("back camera") == b.sensor);
  CHECK(!m.rename(b.sensor, "ROOF camera").empty() && b.sensor->name() == "Back Camera");  // taken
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
  CHECK(m.remove("roof camera"));                     // case-insensitive, like find()
  CHECK(!c.sensor->isConnected());                    // disconnected on removal
  CHECK(m.find("Roof Camera") == nullptr && m.sensors().size() == 2);
  CHECK(!m.remove("Roof Camera"));                    // already gone
  CHECK(m.validateName("Roof Camera").empty());       // name is free again
  CHECK(m.add("sim_ensenso", "Roof Camera").sensor->serialNumber() == "ENS-000004");  // serial not reused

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
    CHECK(r.serialCounters().count("LDR") == 0);                                 // counter of a removed sensor type is dropped
    r.setSerialCounters({{"ENS", 3}});                                           // never lowers a counter
    CHECK(r.serialCounters().at("ENS") == 21);
  }

  // Sensor IDs: whole numbers >= 1, unique, never reused (the failed adds above hand out nothing)
  CHECK(a.sensor->sensorId() == 1 && b.sensor->sensorId() == 2 && c.sensor->sensorId() == 3);
  CHECK(m.findById(2) == b.sensor && !m.findById(0) && !m.findById(-1) && !m.findById(3));   // 3 was removed
  CHECK(m.find("Roof Camera")->sensorId() == 4 && m.idCounter() == 4);                         // 3 is not handed out again
  a.sensor->setSensorId(0); a.sensor->setSensorId(-7);
  CHECK(a.sensor->sensorId() == 1);                                                            // zero / negative are ignored
  {  // the user can change the ID: whole number >= 1 that no other sensor has
    CHECK(m.validateId("1", a.sensor.get()).empty());                       // keeping its own ID is fine
    CHECK(!m.validateId("2", a.sensor.get()).empty());                      // used by Rear Camera
    for (const char* bad : {"", "  ", "0", "00", "-1", "-0", "+3", "1.5", "abc", "1e3", "12 3", "65536", "1000000", "99999999999"})
      CHECK(!m.validateId(bad, a.sensor.get()).empty());
    CHECK(!m.changeId(a.sensor, "0").empty() && !m.changeId(a.sensor, "-5").empty() && !m.changeId(a.sensor, "2").empty());
    CHECK(a.sensor->sensorId() == 1);                                       // refused: unchanged
    CHECK(m.changeId(a.sensor, " 3 ").empty() && a.sensor->sensorId() == 3);   // 3 is free (its sensor was deleted)
    CHECK(m.changeId(a.sensor, "1").empty() && a.sensor->sensorId() == 1);
    CHECK(m.changeId(m.find("Roof Camera"), "50").empty() && m.idCounter() == 50);       // automatic IDs continue above it
    CHECK(m.add("sim_ensenso", "After 50").sensor->sensorId() == 51);
    CHECK(!m.changeId(nullptr, "5").empty());
    m.remove("After 50");
    CHECK(m.changeId(a.sensor, "65535").empty() && a.sensor->sensorId() == 65535);
    CHECK(!m.changeId(a.sensor, "65536").empty() && a.sensor->sensorId() == 65535);
    CHECK(m.add("sim_ensenso", "Wrapped").sensor->sensorId() == 1);         // range used up: smallest free number
    m.remove("Wrapped");
    CHECK(m.changeId(a.sensor, "1").empty());
  }
  {
    wm::SensorManager r;
    r.setIdCounter(10);                                                                        // counter of deleted sensors
    CHECK(r.restore("sim_ensenso", "A", "ENS-000001", 3).sensor->sensorId() == 3);
    CHECK(r.restore("sim_ensenso", "B", "ENS-000002", 0).sensor->sensorId() == 11);            // none stored -> new
    CHECK(r.restore("sim_ensenso", "C", "ENS-000003", -2).sensor->sensorId() == 12);           // negative -> new
    CHECK(r.restore("sim_ensenso", "D", "ENS-000004", 3).sensor->sensorId() == 13);            // already used -> new
    CHECK(r.restore("sim_ensenso", "E", "ENS-000005", 40).sensor->sensorId() == 40 && r.idCounter() == 40);
    CHECK(r.add("sim_ensenso", "F").sensor->sensorId() == 41);
    r.setIdCounter(5);
    CHECK(r.idCounter() == 41);                                                                // never goes backwards
    for (const auto& x : r.sensors()) CHECK(x->sensorId() >= 1);
  }

  // Calibration support / stored result
  CHECK(a.sensor->supportsCalibration());                                       // the Ensenso sits on the robot
  CHECK(a.sensor->calibrationJson().empty());
  a.sensor->setCalibrationJson("{\"x\":1}");
  CHECK(a.sensor->calibrationJson() == "{\"x\":1}");

  // Suggested names
  wm::SensorManager n;
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_1");
  n.add("sim_ensenso", "Ensenso_1");
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_2");
  n.add("sim_ensenso", "ensenso_2");                      // manual name takes the slot
  CHECK(n.suggestName("sim_ensenso") == "Ensenso_3");

  std::printf("%s\n", failures ? "MANAGER TESTS FAILED" : "MANAGER TESTS PASSED");
  return failures ? 1 : 0;
}
