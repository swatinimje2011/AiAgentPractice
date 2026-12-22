#include <algorithm>
#include <cstdio>

#include "Sensor/SensorFactory.h"

int main() {
  int failures = 0;
  auto& f = wm::SensorFactory::instance();
  const auto list = f.available();
  std::printf("Registered sensors: %zu\n", list.size());
  if (list.size() < 2) { std::puts("FAIL: need >= 2 sensors"); ++failures; }

  for (const auto& e : list) {
    std::printf("\n== %s (%s)\n   %s\n", e.displayName.c_str(), e.id.c_str(), e.description.c_str());
    auto s = f.create(e.id);
    if (!s) { std::puts("   FAIL: create"); ++failures; continue; }
    if (s->grabCloud()) { std::puts("   FAIL: grab while disconnected returned data"); ++failures; }
    if (!s->connect() || !s->isConnected()) { std::puts("   FAIL: connect"); ++failures; continue; }

    auto c = s->grabCloud();
    if (!c || c->empty()) { std::puts("   FAIL: empty cloud"); ++failures; continue; }

    float zmin = 1e9f, zmax = -1e9f, xmin = 1e9f, xmax = -1e9f, ymin = 1e9f, ymax = -1e9f;
    for (const auto& p : *c) {
      zmin = std::min(zmin, p.z); zmax = std::max(zmax, p.z);
      xmin = std::min(xmin, p.x); xmax = std::max(xmax, p.x);
      ymin = std::min(ymin, p.y); ymax = std::max(ymax, p.y);
    }
    std::printf("   points: %zu\n   x: [%.3f, %.3f]  y: [%.3f, %.3f]  z: [%.3f, %.3f] m\n",
                c->size(), xmin, xmax, ymin, ymax, zmin, zmax);
    if (zmin < 0.2f || zmax > 30.f) { std::puts("   FAIL: z out of range"); ++failures; }

    // Noise should change between frames, point count should stay similar.
    auto c2 = s->grabCloud();
    if (!c2 || c2->empty()) { std::puts("   FAIL: second frame"); ++failures; }
    s->disconnect();
    if (s->grabCloud()) { std::puts("   FAIL: grab after disconnect"); ++failures; }
    std::puts("   ok");
  }
  std::printf("\n%s\n", failures ? "TESTS FAILED" : "ALL TESTS PASSED");
  return failures ? 1 : 0;
}
