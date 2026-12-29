#include "Model/WheelData.h"

#include <cmath>
#include <cstdio>

namespace wm {

namespace {
std::string range(const char* what, double v, double lo, double hi, const char* unit) {
  if (!std::isfinite(v) || v < lo || v > hi) {
    char buf[128];
    std::snprintf(buf, sizeof buf, "%s must be between %g and %g %s.", what, lo, hi, unit);
    return buf;
  }
  return {};
}
}  // namespace

std::string validate(const WheelData& d) {
  std::string e;
  if (!(e = range("Rim diameter", d.rimDiameterInch, 12, 24, "inch")).empty()) return e;
  if (!(e = range("Rim width", d.rimWidthInch, 4, 14, "inch")).empty()) return e;
  if (!(e = range("Bolt count", d.boltCount, 3, 8, "")).empty()) return e;
  if (!(e = range("Bolt circle (PCD)", d.boltCirclePcdMm, 90, 200, "mm")).empty()) return e;
  if (!(e = range("Bolt hole diameter", d.boltHoleDiameterMm, 10, 25, "mm")).empty()) return e;
  if (!(e = range("Centre bore", d.centreBoreMm, 50, 140, "mm")).empty()) return e;
  if (!(e = range("Offset (ET)", d.offsetEtMm, -30, 70, "mm")).empty()) return e;
  // The bolt holes must fit between the centre bore and the bolt circle.
  if (d.boltCirclePcdMm / 2 - d.boltHoleDiameterMm / 2 <= d.centreBoreMm / 2)
    return "The bolt holes would overlap the centre bore: increase the bolt circle or reduce the bore.";
  return {};
}

std::string describe(const WheelData& d) {
  char buf[160];
  std::snprintf(buf, sizeof buf, "%g\" x %g\", %d x %g mm, bore %g mm, ET %g", d.rimDiameterInch, d.rimWidthInch,
                d.boltCount, d.boltCirclePcdMm, d.centreBoreMm, d.offsetEtMm);
  return buf;
}

}  // namespace wm
