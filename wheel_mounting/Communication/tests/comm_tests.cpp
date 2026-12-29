#include <gtest/gtest.h>

#include <cmath>

#include "FakePlc.h"
#include "Communication/CommInterfaceFactory.h"
#include "Communication/CommInterfaceManager.h"

TEST(CommInterfaceFactory, OffersKukaAbbAndPlc) {
  const auto types = wm::CommInterfaceFactory::instance().available();
  ASSERT_EQ(types.size(), 3);
  EXPECT_EQ(types[0].id, "kuka");
  EXPECT_EQ(types[1].id, "abb");
  EXPECT_EQ(types[2].id, "plc64");
}

TEST(CommInterfaceManager, SuggestsFirstFreeName) {
  wm::CommInterfaceManager m;
  EXPECT_EQ(m.suggestName("kuka"), "KUKA_1");
  EXPECT_EQ(m.suggestName("abb"), "ABB_1");
  EXPECT_EQ(m.suggestName("plc64"), "PLC_1");
  m.add("abb", "ABB_1");
  EXPECT_EQ(m.suggestName("abb"), "ABB_2");                      // next free number
}

/// One interface of each type.
class CommInterfaceManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    a = m.add("kuka", "  Cell Robot ");
    ASSERT_TRUE(a.ok());
    ASSERT_TRUE(m.add("abb", "ABB_1").ok());
    ASSERT_TRUE(m.add("plc64", "Main PLC").ok());
    abb = m.find("ABB_1");
    plc = m.find("Main PLC");
  }
  wm::CommInterfaceManager m;
  decltype(m.add("", "")) a;
  decltype(m.find("")) abb, plc;
};

TEST_F(CommInterfaceManagerTest, NameIsTrimmedAndPortIsEditable) {
  // trimmed
  ASSERT_TRUE(a.ok());
  EXPECT_EQ(a.item->name(), "Cell Robot");
  // defaults
  EXPECT_EQ(a.item->port(), 54600);
  EXPECT_EQ(m.find("ABB_1")->port(), 6510);
  EXPECT_EQ(m.find("Main PLC")->port(), 2000);
  a.item->setPort(7000);
  EXPECT_EQ(m.find("cell robot")->port(), 7000);                // editable
}

TEST_F(CommInterfaceManagerTest, AddRefusesBadNamesAndUnknownTypes) {
  EXPECT_FALSE(m.add("abb", "cell robot").ok());                     // duplicate, case-insensitive, other type
  EXPECT_FALSE(m.add("kuka", "  ").ok());                            // empty
  EXPECT_FALSE(m.add("kuka", std::string(41, 'x')).ok());            // too long
  EXPECT_FALSE(m.add("nope", "X").ok());                             // unknown type
  EXPECT_EQ(m.interfaces().size(), 3);                           // failed adds leave no trace
}

TEST_F(CommInterfaceManagerTest, Rename) {
  EXPECT_TRUE(m.rename(abb, "ABB_1").empty());                       // keeping its own name is fine
  // so is changing only the case
  EXPECT_TRUE(m.rename(abb, "abb_1").empty());
  EXPECT_EQ(abb->name(), "abb_1");
  // trimmed
  EXPECT_TRUE(m.rename(abb, "  Press Robot ").empty());
  EXPECT_EQ(abb->name(), "Press Robot");
  EXPECT_EQ(m.find("ABB_1"), nullptr);
  EXPECT_EQ(m.find("press robot"), abb);
  // taken by another
  EXPECT_FALSE(m.rename(abb, "cell ROBOT").empty());
  EXPECT_EQ(abb->name(), "Press Robot");
  EXPECT_FALSE(m.rename(abb, "").empty());
  EXPECT_FALSE(m.rename(abb, std::string(41, 'x')).empty());
  EXPECT_FALSE(m.rename(nullptr, "X").empty());
  EXPECT_GT(m.validateName("Press Robot").size(), 0);
  EXPECT_TRUE(m.validateName("Press Robot", abb.get()).empty());
}

TEST_F(CommInterfaceManagerTest, ConnectsOnlyWhenSomethingAnswers) {
  EXPECT_FALSE(plc->isConnected());                                  // new interfaces start disconnected
  int freePort = 0;
  { FakePlc gone; freePort = gone.port(); }
  plc->setPort(freePort);
  // nothing there: not connected
  EXPECT_FALSE(plc->connect());
  EXPECT_FALSE(plc->isConnected());
  EXPECT_FALSE(plc->linkError().empty());
  FakePlc fake;
  plc->setPort(fake.port());
  EXPECT_TRUE(plc->connect());
  EXPECT_TRUE(plc->isConnected());
  EXPECT_TRUE(plc->linkError().empty());
  plc->disconnect();
  EXPECT_FALSE(plc->isConnected());
}

TEST_F(CommInterfaceManagerTest, RemoveDisconnects) {
  FakePlc fake;
  plc->setPort(fake.port());
  ASSERT_TRUE(plc->connect());
  // removing disconnects it
  EXPECT_TRUE(m.remove("MAIN plc"));
  EXPECT_FALSE(plc->isConnected());
  EXPECT_FALSE(m.remove("Main PLC"));
  EXPECT_EQ(m.interfaces().size(), 2);
  EXPECT_TRUE(m.validateName("Main PLC").empty());
}

// Every value sits in the bytes of the PLC definition (bytes counted from 1).
TEST(PlcTelegram, Layout) {
  wm::PlcTelegram t;
  t.state = wm::kDone; t.error = 0x0A0B; t.appId = 0x0102; t.sensorId = 65535;
  t.pose = {12.3, -4.5, 100.0, -1.25, 0.5, 90.0};
  const auto b = wm::encode(t);
  const wm::TelegramBytes expected = {0x20, 0x00, 0x0A, 0x0B, 0x01, 0x02, 0xFF, 0xFF, 0x00, 0x00,
                                      0x00, 0x7B, 0xFF, 0xD3, 0x03, 0xE8,    // 123, -45, 1000
                                      0xFF, 0x83, 0x00, 0x32, 0x23, 0x28};   // -125, 50, 9000
  EXPECT_EQ(b, expected);
  const auto r = wm::decode(b);
  EXPECT_EQ(r.state, wm::kDone);
  EXPECT_EQ(r.error, 0x0A0B);
  EXPECT_EQ(r.appId, 0x0102);
  EXPECT_EQ(r.sensorId, 65535);
  EXPECT_EQ(r.pose.xMm, 12.3);
  EXPECT_EQ(r.pose.yMm, -4.5);
  EXPECT_EQ(r.pose.yawDeg, -1.25);
  EXPECT_EQ(r.pose.rollDeg, 90.0);
  EXPECT_EQ(wm::kReset, 1);
  EXPECT_EQ(wm::kReady, 2);
  EXPECT_EQ(wm::kPrepare, 4);
  EXPECT_EQ(wm::kScan, 8);
  EXPECT_EQ(wm::kProcess, 16);
  EXPECT_EQ(wm::kDone, 32);
}

TEST(PlcTelegram, UnusedBitsAreIgnored) {
  wm::TelegramBytes junk{}; junk[0] = 0xC1; junk[1] = junk[8] = junk[9] = 0xFF;                 // unused bits / bytes
  EXPECT_EQ(wm::decode(junk).state, wm::kReset);
  EXPECT_EQ(wm::encode(wm::decode(junk))[1], 0);
}

TEST(PlcTelegram, FitsTelegram) {
  EXPECT_TRUE(wm::fitsTelegram({3276.7, -3276.7, 0, 327.67, 0, 0}));
  EXPECT_FALSE(wm::fitsTelegram({3277, 0, 0, 0, 0, 0}));
  EXPECT_FALSE(wm::fitsTelegram({0, 0, 0, 0, 0, std::nan("")}));
}

TEST(PlcTelegram, ErrorNames) {
  EXPECT_EQ(std::string(wm::errorName(301)), "AppIDNotFound");
  EXPECT_TRUE(std::string(wm::errorName(0)).empty());
  EXPECT_EQ(std::string(wm::errorName(999)), "unknown error");
}

// The process image is exchanged only while connected and cleared on disconnect.
TEST(ICommInterface, ProcessImage) {
  wm::CommInterfaceManager m;
  auto plc2 = m.add("plc64", "Image PLC").item;
  wm::TelegramBytes one{}; one[0] = 1;
  plc2->setInput(one);
  EXPECT_EQ(plc2->input(), wm::TelegramBytes{});
  FakePlc partner;
  partner.send(one);
  plc2->setPort(partner.port());
  EXPECT_TRUE(plc2->connect());
  plc2->setOutput(one);
  const auto until = [](auto done) {
    for (int i = 0; i < 300 && !done(); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(10));
    return done();
  };
  EXPECT_TRUE(until([&] { return plc2->input() == one; }));
  EXPECT_TRUE(until([&] { return partner.received() == one; }));
  plc2->disconnect();
  EXPECT_EQ(plc2->input(), wm::TelegramBytes{});
  EXPECT_EQ(plc2->output(), wm::TelegramBytes{});
}
