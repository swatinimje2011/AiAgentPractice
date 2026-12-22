#include <cstdio>

#include "Communication/CommInterfaceFactory.h"
#include "Communication/CommInterfaceManager.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
  // Types
  const auto types = wm::CommInterfaceFactory::instance().available();
  CHECK(types.size() == 3);
  CHECK(types[0].id == "kuka" && types[1].id == "abb" && types[2].id == "plc64");
  for (const auto& t : types) std::printf("type: %-12s (%s)\n", t.displayName.c_str(), t.id.c_str());

  wm::CommInterfaceManager m;
  CHECK(m.suggestName("kuka") == "KUKA_1");
  CHECK(m.suggestName("abb") == "ABB_1");
  CHECK(m.suggestName("plc64") == "PLC_1");

  auto a = m.add("kuka", "  Cell Robot ");
  CHECK(a.ok() && a.item->name() == "Cell Robot");            // trimmed
  CHECK(m.add("abb", "ABB_1").ok());
  CHECK(m.add("plc64", "Main PLC").ok());
  CHECK(m.suggestName("abb") == "ABB_2");                      // next free number

  CHECK(a.item->port() == 54600 && m.find("ABB_1")->port() == 6510 && m.find("Main PLC")->port() == 502);  // defaults
  a.item->setPort(7000);
  CHECK(m.find("cell robot")->port() == 7000);                // editable

  CHECK(!m.add("abb", "cell robot").ok());                     // duplicate, case-insensitive, other type
  CHECK(!m.add("kuka", "  ").ok());                            // empty
  CHECK(!m.add("kuka", std::string(41, 'x')).ok());            // too long
  CHECK(!m.add("nope", "X").ok());                             // unknown type
  CHECK(m.interfaces().size() == 3);                           // failed adds leave no trace

  // Renaming
  auto abb = m.find("ABB_1");
  CHECK(m.rename(abb, "ABB_1").empty());                       // keeping its own name is fine
  CHECK(m.rename(abb, "abb_1").empty() && abb->name() == "abb_1");  // so is changing only the case
  CHECK(m.rename(abb, "  Press Robot ").empty() && abb->name() == "Press Robot");  // trimmed
  CHECK(m.find("ABB_1") == nullptr && m.find("press robot") == abb);
  CHECK(!m.rename(abb, "cell ROBOT").empty() && abb->name() == "Press Robot");     // taken by another
  CHECK(!m.rename(abb, "").empty() && !m.rename(abb, std::string(41, 'x')).empty());
  CHECK(!m.rename(nullptr, "X").empty());
  CHECK(m.validateName("Press Robot").size() > 0 && m.validateName("Press Robot", abb.get()).empty());

  // Connect / disconnect
  auto plc = m.find("Main PLC");
  CHECK(!plc->isConnected());                                  // new interfaces start disconnected
  CHECK(plc->connect() && plc->isConnected());
  plc->disconnect();
  CHECK(!plc->isConnected());
  plc->connect();
  CHECK(m.remove("MAIN plc") && !plc->isConnected());          // removing disconnects it
  m.add("plc64", "Main PLC");                                  // re-add for the checks below

  CHECK(m.remove("MAIN plc"));
  CHECK(!m.remove("Main PLC"));
  CHECK(m.interfaces().size() == 2 && m.validateName("Main PLC").empty());

  std::printf("%s\n", failures ? "COMM TESTS FAILED" : "COMM TESTS PASSED");
  return failures ? 1 : 0;
}
