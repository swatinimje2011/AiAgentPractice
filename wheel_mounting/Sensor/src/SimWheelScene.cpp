#include "Sensor/SimWheelScene.h"

#include <cmath>

namespace wm {

void SimWheelScene::apply(const WheelSpec& s) {
  constexpr double kInch = 0.0254;
  boltCount = s.boltCount;
  boltCircleRadius = s.boltCirclePcdMm / 2000.0;
  boltHoleRadius = s.boltHoleDiameterMm / 2000.0;
  boreRadius = s.centreBoreMm / 2000.0;
  tyreRadius = s.rimDiameterInch * kInch / 2.0 + 0.10;   // rim + about 10 cm of tyre side wall
}

void SimWheelScene::setOffset(const WheelOffset& o) {
  constexpr double kDeg = M_PI / 180.0;
  wheelTranslation = Eigen::Vector3d(o.xMm, o.yMm, o.zMm) / 1000.0;
  wheelRotation = (Eigen::AngleAxisd(o.yawDeg * kDeg, Eigen::Vector3d::UnitZ()) *
                   Eigen::AngleAxisd(o.pitchDeg * kDeg, Eigen::Vector3d::UnitY()) *
                   Eigen::AngleAxisd(o.rollDeg * kDeg, Eigen::Vector3d::UnitX())).toRotationMatrix();
}

std::optional<SimWheelScene::Hit> SimWheelScene::raycast(const Eigen::Vector3d& dir) const {
  if (dir.z() <= 1e-6) return std::nullopt;

  // Wheel face with holes: intersect the ray with the plane z = 0 of the wheel's own frame.
  const Eigen::Vector3d centre = Eigen::Vector3d(0, 0, wheelDistance) + wheelTranslation;
  const Eigen::Vector3d o = wheelRotation.transpose() * -centre;
  const Eigen::Vector3d d = wheelRotation.transpose() * dir;
  if (d.z() > 1e-6) {
    const double t = -o.z() / d.z();
    const double x = o.x() + d.x() * t, y = o.y() + d.y() * t;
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
