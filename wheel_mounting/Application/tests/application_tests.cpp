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

  AppItem saved{"Restored", "MDL-0007", "Cam", "Robot"};
  auto r = m.restore(saved);
  CHECK(r.ok() && r.app->zeroMeasurementModelId == "MDL-0007" && !m.restore(saved).ok());

  CHECK(m.remove("mount_rear") && !m.remove("mount_rear") && m.apps().size() == 3);
  std::printf("%s\n", failures ? "APPLICATION TESTS FAILED" : "APPLICATION TESTS PASSED");
  return failures ? 1 : 0;
}
