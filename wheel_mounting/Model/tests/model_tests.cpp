#include <gtest/gtest.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <filesystem>

#include "Model/ModelManager.h"

using namespace wm;

static ModelCloudPtr makeCloud(int n) {
  auto c = std::make_shared<ModelCloud>();
  for (int i = 0; i < n; ++i) c->push_back(pcl::PointXYZ(0.001f * i, 0.002f * i, 0.8f));
  c->width = static_cast<uint32_t>(c->size()); c->height = 1; c->is_dense = true;
  return c;
}

TEST(WheelData, DefaultIsValid) {
  WheelData d;
  EXPECT_TRUE(validate(d).empty());
  EXPECT_NE(describe(d).find("5 x 112"), std::string::npos);
}

TEST(WheelData, RefusesValuesOutOfRange) {
  const WheelData d;
  { WheelData x = d; x.rimDiameterInch = 11; EXPECT_FALSE(validate(x).empty()); x.rimDiameterInch = 25; EXPECT_FALSE(validate(x).empty()); }
  { WheelData x = d; x.boltCount = 2; EXPECT_FALSE(validate(x).empty()); x.boltCount = 9; EXPECT_FALSE(validate(x).empty()); }
  { WheelData x = d; x.boltCirclePcdMm = 89; EXPECT_FALSE(validate(x).empty()); }
  { WheelData x = d; x.centreBoreMm = 141; EXPECT_FALSE(validate(x).empty()); }
  { WheelData x = d; x.offsetEtMm = -31; EXPECT_FALSE(validate(x).empty()); x.offsetEtMm = 71; EXPECT_FALSE(validate(x).empty()); }
  { WheelData x = d; x.boltCirclePcdMm = 100; x.centreBoreMm = 90; EXPECT_FALSE(validate(x).empty()); }   // holes overlap the bore
  { WheelData x = d; x.rimWidthInch = std::nan(""); EXPECT_FALSE(validate(x).empty()); }
}

/// Three models (MDL-0001 .. 0003) in a temporary folder.
class ModelManagerTest : public ::testing::Test {
 protected:
  void SetUp() override {
    std::filesystem::remove_all(dir);
    m.setStorageDir(dir / "Models");
    a = m.add("Wheel_FrontLeft", d);
    b = m.add("  Wheel_FrontRight ", d);
    m.add("Wheel_1", d);
    ASSERT_TRUE(a.ok());
    ASSERT_TRUE(b.ok());
  }
  void TearDown() override { std::filesystem::remove_all(dir); }

  const std::filesystem::path dir = std::filesystem::temp_directory_path() / ("wm_model_test_" + std::to_string(getpid()));
  const WheelData d;
  ModelManager m;
  decltype(m.add("", d)) a, b;
};

TEST_F(ModelManagerTest, AddAssignsIdAndTrimsName) {
  ASSERT_TRUE(a.ok());
  EXPECT_EQ(a.model->id, "MDL-0001");
  EXPECT_FALSE(a.model->hasCapture());
  ASSERT_TRUE(b.ok());
  EXPECT_EQ(b.model->name, "Wheel_FrontRight");
  EXPECT_EQ(b.model->id, "MDL-0002");
  EXPECT_EQ(m.find("WHEEL_FRONTLEFT"), a.model);
  EXPECT_EQ(m.findById("MDL-0002"), b.model);
}

TEST_F(ModelManagerTest, AddRefusesBadNamesAndBadWheelData) {
  EXPECT_FALSE(m.add("wheel_frontleft", d).ok());                  // case-insensitive duplicate
  EXPECT_FALSE(m.add("  ", d).ok());
  EXPECT_FALSE(m.add(std::string(41, 'x'), d).ok());
  { WheelData bad = d; bad.boltCount = 1; EXPECT_FALSE(m.add("Bad", bad).ok()); }
}

TEST(ModelManager, SuggestsFirstFreeName) {
  const WheelData d;
  ModelManager m;
  EXPECT_EQ(m.suggestName(), "Wheel_1");
  m.add("Wheel_FrontLeft", d);
  EXPECT_EQ(m.suggestName(), "Wheel_1");
  m.add("Wheel_1", d);
  EXPECT_EQ(m.suggestName(), "Wheel_2");
}

TEST_F(ModelManagerTest, Rename) {
  EXPECT_TRUE(m.rename(a.model, "Wheel_FL").empty());
  EXPECT_EQ(m.find("Wheel_FrontLeft"), nullptr);
  EXPECT_FALSE(m.rename(a.model, "wheel_frontright").empty());
  EXPECT_TRUE(m.rename(a.model, "WHEEL_fl").empty());              // own name in other case is fine
}

TEST_F(ModelManagerTest, StoreCapture) {
  EXPECT_FALSE(m.storeCapture(a.model, nullptr, "Ensenso_1", "ENS-000001").empty());   // empty capture refused
  EXPECT_EQ(m.cloud(a.model), nullptr);
  EXPECT_TRUE(m.storeCapture(a.model, makeCloud(500), "Ensenso_1", "ENS-000001").empty());
  EXPECT_TRUE(a.model->hasCapture());
  EXPECT_EQ(a.model->pointCount, 500);
  EXPECT_FALSE(a.model->capturedAt.empty());
  EXPECT_EQ(a.model->sensorName, "Ensenso_1");
  EXPECT_EQ(a.model->sensorSerial, "ENS-000001");
  EXPECT_TRUE(std::filesystem::exists(dir / "Models" / "MDL-0001.pcd"));
  EXPECT_FALSE(m.setWheelData(a.model, d).empty());                // locked while captured
}

TEST_F(ModelManagerTest, RestoreAfterRestart) {
  ASSERT_TRUE(m.storeCapture(a.model, makeCloud(500), "Ensenso_1", "ENS-000001").empty());
  ModelManager r;                                          // "restart": another manager reads the same folder
  r.setStorageDir(dir / "Models");
  auto ra = r.restore(*a.model);
  ASSERT_TRUE(ra.ok());
  EXPECT_TRUE(ra.model->hasCapture());
  auto c = r.cloud(ra.model);
  ASSERT_TRUE(c);
  EXPECT_EQ(c->size(), 500);
  EXPECT_NEAR(c->points[10].y, 0.02f, 1e-6f);
  r.setIdCounter(m.idCounter());
  EXPECT_EQ(r.add("Next", d).model->id, "MDL-0004");
  EXPECT_FALSE(r.restore(*a.model).ok());                        // same id / name twice
}

TEST_F(ModelManagerTest, DiscardCaptureUnlocksWheelData) {
  m.storeCapture(a.model, makeCloud(500), "Ensenso_1", "ENS-000001");
  m.discardCapture(a.model);
  EXPECT_FALSE(a.model->hasCapture());
  EXPECT_FALSE(std::filesystem::exists(dir / "Models" / "MDL-0001.pcd"));
  EXPECT_EQ(m.cloud(a.model), nullptr);
  WheelData big = d; big.rimDiameterInch = 19;
  EXPECT_TRUE(m.setWheelData(a.model, big).empty());
  EXPECT_EQ(a.model->wheel.rimDiameterInch, 19);
  { WheelData bad = d; bad.boltCount = 12; EXPECT_FALSE(m.setWheelData(a.model, bad).empty()); EXPECT_EQ(a.model->wheel.rimDiameterInch, 19); }
}

TEST_F(ModelManagerTest, RemoveDeletesCloudAndNeverReusesTheId) {
  m.storeCapture(b.model, makeCloud(10), "Ensenso_1", "ENS-000001");
  EXPECT_TRUE(m.remove("wheel_frontright"));
  EXPECT_FALSE(m.remove("wheel_frontright"));
  EXPECT_FALSE(std::filesystem::exists(dir / "Models" / "MDL-0002.pcd"));
  EXPECT_EQ(m.add("Wheel_FrontRight", d).model->id, "MDL-0004");   // MDL-0003 was "Wheel_1"; 0002 is not reused
}

TEST_F(ModelManagerTest, BrokenCloudFileMeansNoCloud) {
  m.storeCapture(a.model, makeCloud(5), "S", "1");
  { FILE* f = std::fopen((dir / "Models" / "MDL-0001.pcd").c_str(), "w"); std::fputs("garbage", f); std::fclose(f); }
  { ModelManager r; r.setStorageDir(dir / "Models"); auto ra = r.restore(*a.model); ASSERT_TRUE(ra.ok()); EXPECT_EQ(r.cloud(ra.model), nullptr); }
}

TEST(ModelManager, WorksInMemoryWithoutStorageDir) {
  const WheelData d;
  ModelManager mem;
  auto x = mem.add("Mem", d).model;
  EXPECT_TRUE(mem.storeCapture(x, makeCloud(3), "S", "1").empty());
  EXPECT_TRUE(mem.cloud(x));
  EXPECT_EQ(mem.cloud(x)->size(), 3);
}
