#include <cmath>
#include <cstdio>

#include "FakePlc.h"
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

  CHECK(a.item->port() == 54600 && m.find("ABB_1")->port() == 6510 && m.find("Main PLC")->port() == 2000);  // defaults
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
  int freePort = 0;
  { FakePlc gone; freePort = gone.port(); }
  plc->setPort(freePort);
  CHECK(!plc->connect() && !plc->isConnected() && !plc->linkError().empty());   // nothing there: not connected
  FakePlc fake;
  plc->setPort(fake.port());
  CHECK(plc->connect() && plc->isConnected() && plc->linkError().empty());
  plc->disconnect();
  CHECK(!plc->isConnected());
  plc->connect();
  CHECK(m.remove("MAIN plc") && !plc->isConnected());          // removing disconnects it
  m.add("plc64", "Main PLC");                                  // re-add for the checks below

  CHECK(m.remove("MAIN plc"));
  CHECK(!m.remove("Main PLC"));
  CHECK(m.interfaces().size() == 2 && m.validateName("Main PLC").empty());

  // Telegram: every value sits in the bytes of the PLC definition (bytes counted from 1)
  {
    wm::PlcTelegram t;
    t.state = wm::kDone; t.error = 0x0A0B; t.appId = 0x0102; t.sensorId = 65535;
    t.pose = {12.3, -4.5, 100.0, -1.25, 0.5, 90.0};
    const auto b = wm::encode(t);
    const wm::TelegramBytes expected = {0x20, 0x00, 0x0A, 0x0B, 0x01, 0x02, 0xFF, 0xFF, 0x00, 0x00,
                                        0x00, 0x7B, 0xFF, 0xD3, 0x03, 0xE8,    // 123, -45, 1000
                                        0xFF, 0x83, 0x00, 0x32, 0x23, 0x28};   // -125, 50, 9000
    CHECK(b == expected);
    const auto r = wm::decode(b);
    CHECK(r.state == wm::kDone && r.error == 0x0A0B && r.appId == 0x0102 && r.sensorId == 65535);
    CHECK(r.pose.xMm == 12.3 && r.pose.yMm == -4.5 && r.pose.yawDeg == -1.25 && r.pose.rollDeg == 90.0);
    CHECK(wm::kReset == 1 && wm::kReady == 2 && wm::kPrepare == 4 && wm::kScan == 8 && wm::kProcess == 16 && wm::kDone == 32);
    wm::TelegramBytes junk{}; junk[0] = 0xC1; junk[1] = junk[8] = junk[9] = 0xFF;                 // unused bits / bytes
    CHECK(wm::decode(junk).state == wm::kReset && wm::encode(wm::decode(junk))[1] == 0);
    CHECK(wm::fitsTelegram({3276.7, -3276.7, 0, 327.67, 0, 0}) && !wm::fitsTelegram({3277, 0, 0, 0, 0, 0}));
    CHECK(!wm::fitsTelegram({0, 0, 0, 0, 0, std::nan("")}));
    CHECK(std::string(wm::errorName(301)) == "AppIDNotFound" && std::string(wm::errorName(0)).empty() && std::string(wm::errorName(999)) == "unknown error");
  }
  // Process image: only while connected, cleared on disconnect
  {
    auto plc2 = m.add("plc64", "Image PLC").item;
    wm::TelegramBytes one{}; one[0] = 1;
    plc2->setInput(one);
    CHECK(plc2->input() == wm::TelegramBytes{});
    FakePlc partner;
    partner.send(one);
    plc2->setPort(partner.port());
    CHECK(plc2->connect());
    plc2->setOutput(one);
    const auto until = [](auto done) {
      for (int i = 0; i < 300 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
      return done();
    };
    CHECK(until([&] { return plc2->input() == one; }) && until([&] { return partner.received() == one; }));
    plc2->disconnect();
    CHECK(plc2->input() == wm::TelegramBytes{} && plc2->output() == wm::TelegramBytes{});
  }

  std::printf("%s\n", failures ? "COMM TESTS FAILED" : "COMM TESTS PASSED");
  return failures ? 1 : 0;
}
