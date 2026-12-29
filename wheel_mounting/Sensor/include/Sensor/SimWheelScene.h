#pragma once
#include <Eigen/Geometry>
#include <optional>

#include "Sensor/WheelSpec.h"

namespace wm {

/// Analytic synthetic scene: a wheel hub (5 bolt holes + centre bore) inside a tyre
/// disc, in front of a car-body plane. Sensors cast rays into it, which lets
/// every sim sensor share one ground truth with its own sampling and noise.
/// Coordinates: sensor at origin, +z looks at the wheel.
class SimWheelScene {
 public:
  struct Hit {
    double range;  ///< distance along the ray [m]
  };

  /// dir must be normalised. Returns nearest hit.
  std::optional<Hit> raycast(const Eigen::Vector3d& dir) const;

  /// Builds the wheel from its data: bolt pattern, bolt holes, centre bore and tyre size.
  /// (Rim width and offset are not simulated: the scene only has the wheel face.)
  void apply(const WheelSpec& spec);

  /// Moves / rotates the wheel (not the car body) relative to its nominal place.
  void setOffset(const WheelOffset& o);

  Eigen::Vector3d wheelTranslation = Eigen::Vector3d::Zero();    ///< [m], sensor axes
  Eigen::Matrix3d wheelRotation = Eigen::Matrix3d::Identity();   ///< about the wheel centre
  double wheelDistance = 0.80;   ///< sensor -> wheel face [m]
  double bodyDistance = 0.95;    ///< sensor -> car body behind the wheel [m]
  double tyreRadius = 0.33;
  double boltCircleRadius = 0.0575;  // 5x112 pattern
  double boltHoleRadius = 0.010;
  int boltCount = 5;
  double boreRadius = 0.030;
  double hubRotationRad = 0.0;   ///< rotate bolt pattern (wheel angle)
};

}  // namespace wm
