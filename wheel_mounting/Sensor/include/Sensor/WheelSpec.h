#pragma once

namespace wm {

/// The wheel in front of the sensor, as far as a simulated sensor needs to know it.
/// (A real sensor just looks at the real wheel and ignores this.)
struct WheelSpec {
  double rimDiameterInch = 17.0;
  int boltCount = 5;
  double boltCirclePcdMm = 112.0;    ///< pitch circle diameter
  double boltHoleDiameterMm = 17.0;
  double centreBoreMm = 66.5;
};

/// Where the simulated wheel is, relative to its nominal place in front of the sensor (sensor axes: +z = viewing
/// direction). Rotation about the wheel centre, R = Rz(yaw) * Ry(pitch) * Rx(roll); yaw turns the wheel on its axle.
struct WheelOffset {
  double xMm = 0, yMm = 0, zMm = 0;
  double yawDeg = 0, pitchDeg = 0, rollDeg = 0;
};

}  // namespace wm
