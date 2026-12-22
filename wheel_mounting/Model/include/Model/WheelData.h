#pragma once
#include <string>

namespace wm {

/// Rim geometry of a wheel. This is what the user enters when creating a Model.
struct WheelData {
  double rimDiameterInch = 17.0;     ///< 12 .. 24
  double rimWidthInch = 7.0;         ///< 4 .. 14
  int boltCount = 5;                 ///< 3 .. 8
  double boltCirclePcdMm = 112.0;    ///< pitch circle diameter, 90 .. 200
  double boltHoleDiameterMm = 17.0;  ///< 10 .. 25
  double centreBoreMm = 66.5;        ///< 50 .. 140
  double offsetEtMm = 40.0;          ///< -30 .. 70

  bool operator==(const WheelData& o) const {
    return rimDiameterInch == o.rimDiameterInch && rimWidthInch == o.rimWidthInch && boltCount == o.boltCount &&
           boltCirclePcdMm == o.boltCirclePcdMm && boltHoleDiameterMm == o.boltHoleDiameterMm &&
           centreBoreMm == o.centreBoreMm && offsetEtMm == o.offsetEtMm;
  }
  bool operator!=(const WheelData& o) const { return !(*this == o); }
};

/// Empty string if the data is plausible for a car wheel, otherwise a user-readable reason.
std::string validate(const WheelData& d);

/// One-line summary, e.g. "17\" x 7\", 5 x 112 mm, bore 66.5 mm, ET 40".
std::string describe(const WheelData& d);

}  // namespace wm
