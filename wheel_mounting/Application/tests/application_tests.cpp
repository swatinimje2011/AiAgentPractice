#include <cstdio>

#include "Application/ApplicationManager.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
  using namespace wm;
  ApplicationManager m;
  CHECK(m.suggestName() == "App_1");
  auto a = m.add("Mount_FrontLeft");
  CHECK(a.ok() && a.app->zeroMeasurementModelId.empty() && a.app->sensorName.empty() && a.app->interfaceName.empty());
  CHECK(!m.add("mount_frontleft").ok() && !m.add("   ").ok() && !m.add(std::string(41, 'x')).ok());
  auto b = m.add("  Mount_Rear ");
  CHECK(b.ok() && b.app->name == "Mount_Rear");
  CHECK(m.suggestName() == "App_1");
  m.add("App_1");
  CHECK(m.suggestName() == "App_2");

  CHECK(m.rename(a.app, "MOUNT_FRONTLEFT").empty());            // own name, other case
  CHECK(!m.rename(a.app, "mount_rear").empty());
  CHECK(m.rename(a.app, "Mount_FL").empty() && m.find("mount_fl") == a.app && !m.find("Mount_FrontLeft"));

  m.setZeroMeasurement(a.app, "MDL-0001"); m.setSensor(a.app, "Ensenso_1"); m.setInterface(a.app, "Main PLC");
  m.setZeroMeasurement(b.app, "MDL-0001"); m.setSensor(b.app, "ensenso_2");

  CHECK(m.usersOf(AppRef::ZeroMeasurement, "MDL-0001").size() == 2);
  CHECK(m.usersOf(AppRef::ZeroMeasurement, "mdl-0001").empty());           // ids are exact
  CHECK(m.usersOf(AppRef::Sensor, "ENSENSO_1").size() == 1);               // names are case-insensitive
  CHECK(m.usersOf(AppRef::Interface, "").empty());                         // "not set" is not a user

  CHECK(m.renameReference(AppRef::Sensor, "ensenso_1", "Front Camera") == 1 && a.app->sensorName == "Front Camera");
  CHECK(m.renameReference(AppRef::Sensor, "Nobody", "X") == 0);
  CHECK(m.clearReference(AppRef::ZeroMeasurement, "MDL-0001") == 2);
  CHECK(a.app->zeroMeasurementModelId.empty() && b.app->zeroMeasurementModelId.empty());
  CHECK(m.clearReference(AppRef::Interface, "main plc") == 1 && a.app->interfaceName.empty());
  CHECK(a.app->sensorName == "Front Camera");                              // other references untouched

  // App IDs: whole numbers >= 1, unique, never reused
  CHECK(a.app->id == 1 && b.app->id == 2 && m.find("App_1")->id == 3 && m.idCounter() == 3);
  CHECK(m.findById(2) == b.app && !m.findById(0) && !m.findById(-1) && !m.findById(99));

  AppItem saved{"Restored", "MDL-0007", "Cam", "Robot"};
  auto r = m.restore(saved);                                                // no ID stored -> next free one
  CHECK(r.ok() && r.app->zeroMeasurementModelId == "MDL-0007" && !m.restore(saved).ok());
  CHECK(r.app->id == 4);

  CHECK(m.remove("mount_rear") && !m.remove("mount_rear") && m.apps().size() == 3);
  CHECK(m.add("After_Delete").app->id == 5);                                // ID 2 is not handed out again
  m.remove("After_Delete");

  {  // the user can change the ID: whole number >= 1 that no other App has
    CHECK(m.validateId("1", a.app.get()).empty() && !m.validateId("3", a.app.get()).empty());   // 3 = App_1; 2 was deleted with Mount_Rear
    for (const char* bad : {"", "  ", "0", "00", "-1", "-0", "+3", "1.5", "abc", "1e3", "12 3", "65536", "1000000", "99999999999"})
      CHECK(!m.validateId(bad, a.app.get()).empty());
    CHECK(!m.changeId(a.app, "0").empty() && !m.changeId(a.app, "-5").empty() && !m.changeId(a.app, "3").empty() && a.app->id == 1);
    CHECK(m.changeId(a.app, " 7 ").empty() && a.app->id == 7 && m.findById(7) == a.app && !m.findById(1));
    CHECK(m.changeId(a.app, "1").empty() && a.app->id == 1);
    CHECK(m.changeId(a.app, "60").empty() && m.idCounter() == 60 && m.add("After_60").app->id == 61);
    CHECK(m.changeId(a.app, "1").empty());
    m.remove("After_60");
    CHECK(!m.changeId(nullptr, "5").empty());
  }

  {  // restoring: stored IDs are kept when valid; zero, negative and repeated ones are replaced
    ApplicationManager n;
    n.setIdCounter(10);                                                     // counter of the deleted Apps
    CHECK(n.restore({"A", "", "", "", 3}).app->id == 3);
    CHECK(n.restore({"B", "", "", "", 0}).app->id == 11);
    CHECK(n.restore({"C", "", "", "", -4}).app->id == 12);
    CHECK(n.restore({"D", "", "", "", 3}).app->id == 13);                   // 3 is taken
    CHECK(n.restore({"E", "", "", "", 20}).app->id == 20 && n.idCounter() == 20);
    CHECK(n.add("F").app->id == 21);
    n.setIdCounter(5);
    CHECK(n.idCounter() == 21);                                             // never goes backwards
    for (const auto& x : n.apps()) CHECK(x->id >= 1);
  }
  std::printf("%s\n", failures ? "APPLICATION TESTS FAILED" : "APPLICATION TESTS PASSED");
  return failures ? 1 : 0;
}
