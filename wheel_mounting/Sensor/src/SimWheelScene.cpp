#include "Sensor/SimWheelScene.h"

#include <cmath>

namespace wm {

std::optional<SimWheelScene::Hit> SimWheelScene::raycast(const Eigen::Vector3d& dir) const {
  if (dir.z() <= 1e-6) return std::nullopt;

  // Wheel face (plane z = wheelDistance), with holes.
  {
    const double t = wheelDistance / dir.z();
    const double x = dir.x() * t, y = dir.y() * t;
    const double r = std::hypot(x, y);
    bool solid = r <= tyreRadius && r >= boreRadius;
    if (solid) {
      for (int i = 0; i < boltCount; ++i) {
        const double a = hubRotationRad + 2.0 * M_PI * i / boltCount;
        const double bx = boltCircleRadius * std::cos(a);
        const double by = boltCircleRadius * std::sin(a);
        if (std::hypot(x - bx, y - by) < boltHoleRadius) {
          solid = false;
          break;
        }
      }
    }
    if (solid) return Hit{t * dir.norm()};
  }

  // Car body behind the wheel (holes/bore see through to it).
  const double t = bodyDistance / dir.z();
  return Hit{t * dir.norm()};
}

}  // namespace wm
