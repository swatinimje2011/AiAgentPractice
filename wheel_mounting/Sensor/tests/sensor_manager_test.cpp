#include <gtest/gtest.h>

#include "Sensor/SensorManager.h"

/// Three sensors: Front, Rear and Roof Camera (IDs 1 .. 3).
class SensorManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    a = m.add("sim_ensenso", "  Front Camera ");
    b = m.add("sim_ensenso", "Rear Camera");
    c = m.add("sim_ensenso", "Roof Camera");
    ASSERT_TRUE(a.ok());
    ASSERT_TRUE(b.ok());
    ASSERT_TRUE(c.ok());
  }
  wm::SensorManager m;
  decltype(m.add("", "")) a, b, c;
};

TEST_F(SensorManagerTest, AddTrimsNameAndAssignsSerial) {
  EXPECT_EQ(a.sensor->name(), "Front Camera");          // trimmed
  EXPECT_EQ(a.sensor->serialNumber(), "ENS-000001");
  EXPECT_EQ(b.sensor->serialNumber(), "ENS-000002");     // unique per type
  EXPECT_EQ(c.sensor->serialNumber(), "ENS-000003");
  EXPECT_EQ(m.find("rear camera"), b.sensor);
}

TEST_F(SensorManagerTest, AddRefusesBadNamesAndUnknownTypes) {
  EXPECT_FALSE(m.add("sim_ensenso", "Front Camera").ok());   // duplicate name
  EXPECT_FALSE(m.add("sim_ensenso", "front camera").ok());   // case-insensitive
  EXPECT_FALSE(m.add("sim_ensenso", "   ").ok());            // empty
  EXPECT_FALSE(m.add("sim_ensenso", std::string(41, 'x')).ok());
  EXPECT_FALSE(m.add("no_such_type", "X").ok());
  EXPECT_FALSE(m.add("sim_lidar", "Roof Lidar").ok());       // the LiDAR no longer exists
  EXPECT_EQ(m.sensors().size(), 3);                      // failed adds leave no trace
}

TEST_F(SensorManagerTest, Rename) {
  EXPECT_TRUE(m.rename(b.sensor, "Rear Camera").empty());                       // own name is fine
  // case only
  EXPECT_TRUE(m.rename(b.sensor, "rear camera").empty());
  EXPECT_EQ(b.sensor->name(), "rear camera");
  EXPECT_TRUE(m.rename(b.sensor, "  Back Camera ").empty());
  EXPECT_EQ(b.sensor->name(), "Back Camera");
  EXPECT_EQ(m.find("Rear Camera"), nullptr);
  EXPECT_EQ(m.find("back camera"), b.sensor);
  // taken
  EXPECT_FALSE(m.rename(b.sensor, "ROOF camera").empty());
  EXPECT_EQ(b.sensor->name(), "Back Camera");
  EXPECT_FALSE(m.rename(b.sensor, "").empty());
  EXPECT_FALSE(m.rename(b.sensor, std::string(41, 'x')).empty());
  EXPECT_FALSE(m.rename(nullptr, "X").empty());
  EXPECT_EQ(b.sensor->serialNumber(), "ENS-000002");                        // serial never changes
  EXPECT_GT(m.validateName("Back Camera").size(), 0);
  EXPECT_TRUE(m.validateName("Back Camera", b.sensor.get()).empty());
}

TEST_F(SensorManagerTest, ConnectedSensors) {
  b.sensor->connect();
  EXPECT_EQ(m.connectedSensors().size(), 1);
  EXPECT_EQ(m.connectedSensors()[0], b.sensor);
  b.sensor->disconnect();
  EXPECT_TRUE(m.connectedSensors().empty());
}

TEST_F(SensorManagerTest, NothingIsConnectedAtTheStart) { EXPECT_TRUE(m.connectedSensors().empty()); }

TEST_F(SensorManagerTest, Remove) {
  c.sensor->connect();
  EXPECT_TRUE(m.remove("roof camera"));                     // case-insensitive, like find()
  EXPECT_FALSE(c.sensor->isConnected());                    // disconnected on removal
  EXPECT_EQ(m.find("Roof Camera"), nullptr);
  EXPECT_EQ(m.sensors().size(), 2);
  EXPECT_FALSE(m.remove("Roof Camera"));                    // already gone
  EXPECT_TRUE(m.validateName("Roof Camera").empty());       // name is free again
  EXPECT_EQ(m.add("sim_ensenso", "Roof Camera").sensor->serialNumber(), "ENS-000004");  // serial not reused
}

TEST(SensorManager, RestoreKeepsSerialsAndNeverReusesThem) {
  wm::SensorManager r;
  auto x = r.restore("sim_ensenso", "Old Camera", "ENS-000007");
  ASSERT_TRUE(x.ok());
  EXPECT_EQ(x.sensor->serialNumber(), "ENS-000007");
  EXPECT_EQ(x.sensor->name(), "Old Camera");
  EXPECT_FALSE(r.restore("sim_ensenso", "old camera", "ENS-000008").ok());          // same name rules
  EXPECT_FALSE(r.restore("bogus", "Y", "X-1").ok());
  EXPECT_EQ(r.add("sim_ensenso", "Fresh").sensor->serialNumber(), "ENS-000008");  // continues after the highest
  r.setSerialCounters({{"ENS", 20}, {"LDR", 5}});                              // saved counters (a deleted sensor had #20)
  EXPECT_EQ(r.add("sim_ensenso", "After 20").sensor->serialNumber(), "ENS-000021");
  EXPECT_EQ(r.serialCounters().count("LDR"), 0);                                 // counter of a removed sensor type is dropped
  r.setSerialCounters({{"ENS", 3}});                                           // never lowers a counter
  EXPECT_EQ(r.serialCounters().at("ENS"), 21);
}

TEST_F(SensorManagerTest, IdsAreUniqueAndNeverReused) {
  EXPECT_EQ(a.sensor->sensorId(), 1);
  EXPECT_EQ(b.sensor->sensorId(), 2);
  EXPECT_EQ(c.sensor->sensorId(), 3);
  m.remove("Roof Camera");
  m.add("sim_ensenso", "Roof Camera");
  // 3 was removed
  EXPECT_EQ(m.findById(2), b.sensor);
  EXPECT_FALSE(m.findById(0));
  EXPECT_FALSE(m.findById(-1));
  EXPECT_FALSE(m.findById(3));
  // 3 is not handed out again
  EXPECT_EQ(m.find("Roof Camera")->sensorId(), 4);
  EXPECT_EQ(m.idCounter(), 4);
  a.sensor->setSensorId(0); a.sensor->setSensorId(-7);
  EXPECT_EQ(a.sensor->sensorId(), 1);                                                            // zero / negative are ignored
}

TEST_F(SensorManagerTest, IdCanBeChanged) {   // whole number >= 1 that no other sensor has
  m.remove("Roof Camera");
  m.add("sim_ensenso", "Roof Camera");        // ID 4; 3 is free
  EXPECT_TRUE(m.validateId("1", a.sensor.get()).empty());                       // keeping its own ID is fine
  EXPECT_FALSE(m.validateId("2", a.sensor.get()).empty());                      // used by Rear Camera
  for (const char* bad : {"", "  ", "0", "00", "-1", "-0", "+3", "1.5", "abc", "1e3", "12 3", "65536", "1000000", "99999999999"})
    EXPECT_FALSE(m.validateId(bad, a.sensor.get()).empty());
  EXPECT_FALSE(m.changeId(a.sensor, "0").empty());
  EXPECT_FALSE(m.changeId(a.sensor, "-5").empty());
  EXPECT_FALSE(m.changeId(a.sensor, "2").empty());
  EXPECT_EQ(a.sensor->sensorId(), 1);                                       // refused: unchanged
  // 3 is free (its sensor was deleted)
  EXPECT_TRUE(m.changeId(a.sensor, " 3 ").empty());
  EXPECT_EQ(a.sensor->sensorId(), 3);
  EXPECT_TRUE(m.changeId(a.sensor, "1").empty());
  EXPECT_EQ(a.sensor->sensorId(), 1);
  // automatic IDs continue above it
  EXPECT_TRUE(m.changeId(m.find("Roof Camera"), "50").empty());
  EXPECT_EQ(m.idCounter(), 50);
  EXPECT_EQ(m.add("sim_ensenso", "After 50").sensor->sensorId(), 51);
  EXPECT_FALSE(m.changeId(nullptr, "5").empty());
  m.remove("After 50");
  EXPECT_TRUE(m.changeId(a.sensor, "65535").empty());
  EXPECT_EQ(a.sensor->sensorId(), 65535);
  EXPECT_FALSE(m.changeId(a.sensor, "65536").empty());
  EXPECT_EQ(a.sensor->sensorId(), 65535);
  EXPECT_EQ(m.add("sim_ensenso", "Wrapped").sensor->sensorId(), 1);         // range used up: smallest free number
}

TEST(SensorManager, RestoreKeepsValidIdsAndReplacesOthers) {
  wm::SensorManager r;
  r.setIdCounter(10);                                                                        // counter of deleted sensors
  EXPECT_EQ(r.restore("sim_ensenso", "A", "ENS-000001", 3).sensor->sensorId(), 3);
  EXPECT_EQ(r.restore("sim_ensenso", "B", "ENS-000002", 0).sensor->sensorId(), 11);            // none stored -> new
  EXPECT_EQ(r.restore("sim_ensenso", "C", "ENS-000003", -2).sensor->sensorId(), 12);           // negative -> new
  EXPECT_EQ(r.restore("sim_ensenso", "D", "ENS-000004", 3).sensor->sensorId(), 13);            // already used -> new
  EXPECT_EQ(r.restore("sim_ensenso", "E", "ENS-000005", 40).sensor->sensorId(), 40);
  EXPECT_EQ(r.idCounter(), 40);
  EXPECT_EQ(r.add("sim_ensenso", "F").sensor->sensorId(), 41);
  r.setIdCounter(5);
  EXPECT_EQ(r.idCounter(), 41);                                                                // never goes backwards
  for (const auto& x : r.sensors()) EXPECT_GE(x->sensorId(), 1);
}

TEST_F(SensorManagerTest, CalibrationResultIsStored) {
  EXPECT_TRUE(a.sensor->supportsCalibration());                                       // the Ensenso sits on the robot
  EXPECT_TRUE(a.sensor->calibrationJson().empty());
  a.sensor->setCalibrationJson("{\"x\":1}");
  EXPECT_EQ(a.sensor->calibrationJson(), "{\"x\":1}");
}

TEST(SensorManager, SuggestsFirstFreeName) {
  wm::SensorManager n;
  EXPECT_EQ(n.suggestName("sim_ensenso"), "Ensenso_1");
  n.add("sim_ensenso", "Ensenso_1");
  EXPECT_EQ(n.suggestName("sim_ensenso"), "Ensenso_2");
  n.add("sim_ensenso", "ensenso_2");                      // manual name takes the slot
  EXPECT_EQ(n.suggestName("sim_ensenso"), "Ensenso_3");
}
