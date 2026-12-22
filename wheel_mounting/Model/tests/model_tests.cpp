#include <cstdio>
#include <filesystem>
#include <unistd.h>

#include "Model/ModelManager.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

static wm::ModelCloudPtr makeCloud(int n) {
  auto c = std::make_shared<wm::ModelCloud>();
  for (int i = 0; i < n; ++i) c->push_back(pcl::PointXYZ(0.001f * i, 0.002f * i, 0.8f));
  c->width = static_cast<uint32_t>(c->size()); c->height = 1; c->is_dense = true;
  return c;
}

int main() {
  using namespace wm;

  // ---- wheel data ----
  WheelData d;
  CHECK(validate(d).empty());
  { WheelData x = d; x.rimDiameterInch = 11; CHECK(!validate(x).empty()); x.rimDiameterInch = 25; CHECK(!validate(x).empty()); }
  { WheelData x = d; x.boltCount = 2; CHECK(!validate(x).empty()); x.boltCount = 9; CHECK(!validate(x).empty()); }
  { WheelData x = d; x.boltCirclePcdMm = 89; CHECK(!validate(x).empty()); }
  { WheelData x = d; x.centreBoreMm = 141; CHECK(!validate(x).empty()); }
  { WheelData x = d; x.offsetEtMm = -31; CHECK(!validate(x).empty()); x.offsetEtMm = 71; CHECK(!validate(x).empty()); }
  { WheelData x = d; x.boltCirclePcdMm = 100; x.centreBoreMm = 90; CHECK(!validate(x).empty()); }   // holes overlap the bore
  { WheelData x = d; x.rimWidthInch = std::nan(""); CHECK(!validate(x).empty()); }
  CHECK(describe(d).find("5 x 112") != std::string::npos);

  const auto dir = std::filesystem::temp_directory_path() / ("wm_model_test_" + std::to_string(getpid()));
  std::filesystem::remove_all(dir);

  // ---- names, ids ----
  ModelManager m;
  m.setStorageDir(dir / "Models");
  CHECK(m.suggestName() == "Wheel_1");
  auto a = m.add("Wheel_FrontLeft", d);
  CHECK(a.ok() && a.model->id == "MDL-0001" && !a.model->hasCapture());
  CHECK(!m.add("wheel_frontleft", d).ok());                  // case-insensitive duplicate
  CHECK(!m.add("  ", d).ok());
  CHECK(!m.add(std::string(41, 'x'), d).ok());
  { WheelData bad = d; bad.boltCount = 1; CHECK(!m.add("Bad", bad).ok()); }
  auto b = m.add("  Wheel_FrontRight ", d);
  CHECK(b.ok() && b.model->name == "Wheel_FrontRight" && b.model->id == "MDL-0002");
  CHECK(m.suggestName() == "Wheel_1");
  m.add("Wheel_1", d);
  CHECK(m.suggestName() == "Wheel_2");
  CHECK(m.find("WHEEL_FRONTLEFT") == a.model && m.findById("MDL-0002") == b.model);

  CHECK(m.rename(a.model, "Wheel_FL").empty() && m.find("Wheel_FrontLeft") == nullptr);
  CHECK(!m.rename(a.model, "wheel_frontright").empty());
  CHECK(m.rename(a.model, "WHEEL_fl").empty());              // own name in other case is fine

  // ---- capture, save, restore ----
  CHECK(!m.storeCapture(a.model, nullptr, "Ensenso_1", "ENS-000001").empty());   // empty capture refused
  CHECK(m.cloud(a.model) == nullptr);
  CHECK(m.storeCapture(a.model, makeCloud(500), "Ensenso_1", "ENS-000001").empty());
  CHECK(a.model->hasCapture() && a.model->pointCount == 500 && !a.model->capturedAt.empty());
  CHECK(a.model->sensorName == "Ensenso_1" && a.model->sensorSerial == "ENS-000001");
  CHECK(std::filesystem::exists(dir / "Models" / "MDL-0001.pcd"));
  CHECK(!m.setWheelData(a.model, d).empty());                // locked while captured

  {
    ModelManager r;                                          // "restart": another manager reads the same folder
    r.setStorageDir(dir / "Models");
    auto ra = r.restore(*a.model);
    CHECK(ra.ok() && ra.model->hasCapture());
    auto c = r.cloud(ra.model);
    CHECK(c && c->size() == 500 && std::abs(c->points[10].y - 0.02f) < 1e-6f);
    r.setIdCounter(m.idCounter());
    CHECK(r.add("Next", d).model->id == "MDL-0004");
    CHECK(!r.restore(*a.model).ok());                        // same id / name twice
  }

  // ---- discard, unlock, ids never reused ----
  m.discardCapture(a.model);
  CHECK(!a.model->hasCapture() && !std::filesystem::exists(dir / "Models" / "MDL-0001.pcd") && m.cloud(a.model) == nullptr);
  WheelData big = d; big.rimDiameterInch = 19;
  CHECK(m.setWheelData(a.model, big).empty() && a.model->wheel.rimDiameterInch == 19);
  { WheelData bad = d; bad.boltCount = 12; CHECK(!m.setWheelData(a.model, bad).empty() && a.model->wheel.rimDiameterInch == 19); }

  m.storeCapture(b.model, makeCloud(10), "Ensenso_1", "ENS-000001");
  CHECK(m.remove("wheel_frontright") && !m.remove("wheel_frontright"));
  CHECK(!std::filesystem::exists(dir / "Models" / "MDL-0002.pcd"));
  CHECK(m.add("Wheel_FrontRight", d).model->id == "MDL-0004");   // MDL-0003 was "Wheel_1"; 0002 is not reused

  // a broken cloud file does not crash: the model just has no cloud
  m.storeCapture(a.model, makeCloud(5), "S", "1");
  { FILE* f = std::fopen((dir / "Models" / "MDL-0001.pcd").c_str(), "w"); std::fputs("garbage", f); std::fclose(f); }
  { ModelManager r; r.setStorageDir(dir / "Models"); auto ra = r.restore(*a.model); CHECK(ra.ok() && r.cloud(ra.model) == nullptr); }

  // in-memory only (no storage dir)
  { ModelManager mem; auto x = mem.add("Mem", d).model;
    CHECK(mem.storeCapture(x, makeCloud(3), "S", "1").empty() && mem.cloud(x) && mem.cloud(x)->size() == 3); }

  std::filesystem::remove_all(dir);
  std::printf("%s\n", failures ? "MODEL TESTS FAILED" : "MODEL TESTS PASSED");
  return failures ? 1 : 0;
}
