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

}  // namespace wm
