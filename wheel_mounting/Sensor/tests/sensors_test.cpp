#include <gtest/gtest.h>

#include <algorithm>

#include "Sensor/SensorFactory.h"

TEST(SensorFactory, OffersExactlyTheEnsenso) {
  const auto list = wm::SensorFactory::instance().available();
  ASSERT_EQ(list.size(), 1u);
  EXPECT_EQ(list[0].id, "sim_ensenso");
}

class SimEnsensoTest : public ::testing::Test {
 protected:
  void SetUp() override { ASSERT_TRUE(s = wm::SensorFactory::instance().create("sim_ensenso")); }
  void connect() {
    ASSERT_TRUE(s->connect());
    ASSERT_TRUE(s->isConnected());
  }
  decltype(wm::SensorFactory::instance().create("")) s;
};

TEST_F(SimEnsensoTest, DeliversNothingWhileDisconnected) {
  EXPECT_FALSE(s->grabCloud());
  connect();
  s->disconnect();
  EXPECT_FALSE(s->grabCloud());
}

TEST_F(SimEnsensoTest, DeliversPointsInRange) {
  connect();
  for (int frame = 0; frame < 2; ++frame) {
    const auto c = s->grabCloud();
    ASSERT_TRUE(c);
    ASSERT_FALSE(c->empty());
    const auto [lo, hi] = std::minmax_element(c->begin(), c->end(), [](const auto& p, const auto& q) { return p.z < q.z; });
    EXPECT_GE(lo->z, 0.2f);
    EXPECT_LE(hi->z, 30.f);
  }
}

// A bigger centre bore and bigger bolt holes let more of the car body (further away) show through.
TEST_F(SimEnsensoTest, WheelUnderTestChangesTheCloud) {
  connect();
  const auto farPoints = [&](const wm::WheelSpec& w) {
    s->setWheelUnderTest(w);
    const auto cloud = s->grabCloud();
    return cloud ? std::count_if(cloud->begin(), cloud->end(), [](const auto& p) { return p.z > 0.9f; }) : 0;
  };
  wm::WheelSpec small, big;
  small.centreBoreMm = 60;  small.boltHoleDiameterMm = 12;
  big.centreBoreMm = 110;   big.boltHoleDiameterMm = 20;
  EXPECT_GT(farPoints(big), farPoints(small));
}
