#include "Communication/PlcTelegram.h"

#include <algorithm>
#include <cmath>

namespace wm {

namespace {
constexpr double kCountsPerMm = 10.0;
constexpr double kCountsPerDeg = 100.0;

// `byteNo` counts from 1, as in the PLC definition.
void put16(TelegramBytes& b, std::size_t byteNo, std::uint16_t v) {
  b[byteNo - 1] = static_cast<std::uint8_t>(v >> 8);
  b[byteNo] = static_cast<std::uint8_t>(v & 0xFF);
}
std::uint16_t get16(const TelegramBytes& b, std::size_t byteNo) {
  return static_cast<std::uint16_t>((b[byteNo - 1] << 8) | b[byteNo]);
}

bool fits(double value, double scale) { return std::abs(value * scale) <= 32767.0; }   // false for NaN

void putScaled(TelegramBytes& b, std::size_t byteNo, double value, double scale) {
  const double counts = std::isnan(value) ? 0.0 : std::clamp(std::round(value * scale), -32767.0, 32767.0);
  put16(b, byteNo, static_cast<std::uint16_t>(static_cast<std::int16_t>(counts)));
}
double getScaled(const TelegramBytes& b, std::size_t byteNo, double scale) {
  return static_cast<std::int16_t>(get16(b, byteNo)) / scale;
}
}  // namespace

const char* errorName(std::uint16_t code) {
  switch (static_cast<ErrorCode>(code)) {
    case ErrorCode::None: return "";
    case ErrorCode::SensorConnectionError: return "SensorConnectionError";
    case ErrorCode::SensorGrabFailed: return "SensorGrabFailed";
    case ErrorCode::SensorIsNotCalibrated: return "SensorIsNotCalibrated";
    case ErrorCode::ZeroMeasurementNotPresent: return "ZeroMeasurementNotPresent";
    case ErrorCode::AppIDNotFound: return "AppIDNotFound";
    case ErrorCode::SensorIDNotFound: return "SensorIDNotFound";
    case ErrorCode::PrepareFailed: return "PrepareFailed";
    case ErrorCode::ConnectionLost: return "ConnectionLost";
    case ErrorCode::ProcessingFailed: return "ProcessingFailed";
    case ErrorCode::InvalidResult: return "InvalidResult";
    case ErrorCode::InvalidCommand: return "InvalidCommand";
  }
  return "unknown error";
}

bool fitsTelegram(const PoseDiff& p) {
  return fits(p.xMm, kCountsPerMm) && fits(p.yMm, kCountsPerMm) && fits(p.zMm, kCountsPerMm) &&
         fits(p.yawDeg, kCountsPerDeg) && fits(p.pitchDeg, kCountsPerDeg) && fits(p.rollDeg, kCountsPerDeg);
}

TelegramBytes encode(const PlcTelegram& t) {
  TelegramBytes b{};
  b[0] = t.state & kAllStates;
  put16(b, 3, t.error);
  put16(b, 5, t.appId);
  put16(b, 7, t.sensorId);
  putScaled(b, 11, t.pose.xMm, kCountsPerMm);
  putScaled(b, 13, t.pose.yMm, kCountsPerMm);
  putScaled(b, 15, t.pose.zMm, kCountsPerMm);
  putScaled(b, 17, t.pose.yawDeg, kCountsPerDeg);
  putScaled(b, 19, t.pose.pitchDeg, kCountsPerDeg);
  putScaled(b, 21, t.pose.rollDeg, kCountsPerDeg);
  return b;
}

PlcTelegram decode(const TelegramBytes& b) {
  PlcTelegram t;
  t.state = b[0] & kAllStates;
  t.error = get16(b, 3);
  t.appId = get16(b, 5);
  t.sensorId = get16(b, 7);
  t.pose.xMm = getScaled(b, 11, kCountsPerMm);
  t.pose.yMm = getScaled(b, 13, kCountsPerMm);
  t.pose.zMm = getScaled(b, 15, kCountsPerMm);
  t.pose.yawDeg = getScaled(b, 17, kCountsPerDeg);
  t.pose.pitchDeg = getScaled(b, 19, kCountsPerDeg);
  t.pose.rollDeg = getScaled(b, 21, kCountsPerDeg);
  return t;
}

}  // namespace wm
