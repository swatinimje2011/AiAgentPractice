#include <gtest/gtest.h>

#include "Application/ApplicationManager.h"

using namespace wm;

/// Three Apps with the IDs 1 .. 3.
class ApplicationManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    a = m.add("Mount_FrontLeft");
    b = m.add("  Mount_Rear ");
    m.add("App_1");
    ASSERT_TRUE(a.ok());
    ASSERT_TRUE(b.ok());
  }
  ApplicationManager m;
  decltype(m.add("")) a, b;
};

TEST_F(ApplicationManagerTest, NewAppHasNoReferences) {
  ASSERT_TRUE(a.ok());
  EXPECT_TRUE(a.app->zeroMeasurementModelId.empty());
  EXPECT_TRUE(a.app->sensorName.empty());
  EXPECT_TRUE(a.app->interfaceName.empty());
}

TEST_F(ApplicationManagerTest, NamesAreTrimmedUniqueAndLimited) {
  ASSERT_TRUE(b.ok());
  EXPECT_EQ(b.app->name, "Mount_Rear");
  EXPECT_FALSE(m.add("mount_frontleft").ok());
  EXPECT_FALSE(m.add("   ").ok());
  EXPECT_FALSE(m.add(std::string(41, 'x')).ok());
}

TEST(ApplicationManager, SuggestsFirstFreeName) {
  ApplicationManager m;
  EXPECT_EQ(m.suggestName(), "App_1");
  m.add("Mount_Rear");
  EXPECT_EQ(m.suggestName(), "App_1");
  m.add("App_1");
  EXPECT_EQ(m.suggestName(), "App_2");
}

TEST_F(ApplicationManagerTest, Rename) {
  EXPECT_TRUE(m.rename(a.app, "MOUNT_FRONTLEFT").empty());            // own name, other case
  EXPECT_FALSE(m.rename(a.app, "mount_rear").empty());
  EXPECT_TRUE(m.rename(a.app, "Mount_FL").empty());
  EXPECT_EQ(m.find("mount_fl"), a.app);
  EXPECT_FALSE(m.find("Mount_FrontLeft"));
}

TEST_F(ApplicationManagerTest, References) {
  m.setZeroMeasurement(a.app, "MDL-0001"); m.setSensor(a.app, "Ensenso_1"); m.setInterface(a.app, "Main PLC");
  m.setZeroMeasurement(b.app, "MDL-0001"); m.setSensor(b.app, "ensenso_2");

  EXPECT_EQ(m.usersOf(AppRef::ZeroMeasurement, "MDL-0001").size(), 2);
  EXPECT_TRUE(m.usersOf(AppRef::ZeroMeasurement, "mdl-0001").empty());           // ids are exact
  EXPECT_EQ(m.usersOf(AppRef::Sensor, "ENSENSO_1").size(), 1);               // names are case-insensitive
  EXPECT_TRUE(m.usersOf(AppRef::Interface, "").empty());                         // "not set" is not a user

  EXPECT_EQ(m.renameReference(AppRef::Sensor, "ensenso_1", "Front Camera"), 1);
  EXPECT_EQ(a.app->sensorName, "Front Camera");
  EXPECT_EQ(m.renameReference(AppRef::Sensor, "Nobody", "X"), 0);
  EXPECT_EQ(m.clearReference(AppRef::ZeroMeasurement, "MDL-0001"), 2);
  EXPECT_TRUE(a.app->zeroMeasurementModelId.empty());
  EXPECT_TRUE(b.app->zeroMeasurementModelId.empty());
  EXPECT_EQ(m.clearReference(AppRef::Interface, "main plc"), 1);
  EXPECT_TRUE(a.app->interfaceName.empty());
  EXPECT_EQ(a.app->sensorName, "Front Camera");                              // other references untouched
}

TEST_F(ApplicationManagerTest, IdsCountUpFromOne) {
  EXPECT_EQ(a.app->id, 1);
  EXPECT_EQ(b.app->id, 2);
  EXPECT_EQ(m.find("App_1")->id, 3);
  EXPECT_EQ(m.idCounter(), 3);
  EXPECT_EQ(m.findById(2), b.app);
  EXPECT_FALSE(m.findById(0));
  EXPECT_FALSE(m.findById(-1));
  EXPECT_FALSE(m.findById(99));
}

TEST_F(ApplicationManagerTest, IdsAreNeverReused) {
  AppItem saved{"Restored", "MDL-0007", "Cam", "Robot"};
  auto r = m.restore(saved);                                                // no ID stored -> next free one
  ASSERT_TRUE(r.ok());
  EXPECT_EQ(r.app->zeroMeasurementModelId, "MDL-0007");
  EXPECT_FALSE(m.restore(saved).ok());
  EXPECT_EQ(r.app->id, 4);

  EXPECT_TRUE(m.remove("mount_rear"));
  EXPECT_FALSE(m.remove("mount_rear"));
  EXPECT_EQ(m.apps().size(), 3);
  EXPECT_EQ(m.add("After_Delete").app->id, 5);                                // ID 2 is not handed out again
}

TEST_F(ApplicationManagerTest, IdCanBeChanged) {   // whole number >= 1 that no other App has
  m.remove("Mount_Rear");
  // 3 = App_1; 2 was deleted with Mount_Rear
  EXPECT_TRUE(m.validateId("1", a.app.get()).empty());
  EXPECT_FALSE(m.validateId("3", a.app.get()).empty());
  for (const char* bad : {"", "  ", "0", "00", "-1", "-0", "+3", "1.5", "abc", "1e3", "12 3", "65536", "1000000", "99999999999"})
    EXPECT_FALSE(m.validateId(bad, a.app.get()).empty());
  EXPECT_FALSE(m.changeId(a.app, "0").empty());
  EXPECT_FALSE(m.changeId(a.app, "-5").empty());
  EXPECT_FALSE(m.changeId(a.app, "3").empty());
  EXPECT_EQ(a.app->id, 1);
  EXPECT_TRUE(m.changeId(a.app, " 7 ").empty());
  EXPECT_EQ(a.app->id, 7);
  EXPECT_EQ(m.findById(7), a.app);
  EXPECT_FALSE(m.findById(1));
  EXPECT_TRUE(m.changeId(a.app, "1").empty());
  EXPECT_EQ(a.app->id, 1);
  EXPECT_TRUE(m.changeId(a.app, "60").empty());
  EXPECT_EQ(m.idCounter(), 60);
  EXPECT_EQ(m.add("After_60").app->id, 61);
  EXPECT_TRUE(m.changeId(a.app, "1").empty());
  m.remove("After_60");
  EXPECT_FALSE(m.changeId(nullptr, "5").empty());
}

TEST(ApplicationManager, RestoreKeepsValidIdsAndReplacesOthers) {
  ApplicationManager n;
  n.setIdCounter(10);                                                     // counter of the deleted Apps
  EXPECT_EQ(n.restore({"A", "", "", "", 3}).app->id, 3);
  EXPECT_EQ(n.restore({"B", "", "", "", 0}).app->id, 11);
  EXPECT_EQ(n.restore({"C", "", "", "", -4}).app->id, 12);
  EXPECT_EQ(n.restore({"D", "", "", "", 3}).app->id, 13);                   // 3 is taken
  EXPECT_EQ(n.restore({"E", "", "", "", 20}).app->id, 20);
  EXPECT_EQ(n.idCounter(), 20);
  EXPECT_EQ(n.add("F").app->id, 21);
  n.setIdCounter(5);
  EXPECT_EQ(n.idCounter(), 21);                                             // never goes backwards
  for (const auto& x : n.apps()) EXPECT_GE(x->id, 1);
}
