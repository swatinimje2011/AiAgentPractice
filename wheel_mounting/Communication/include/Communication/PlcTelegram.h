#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace wm {

/// The telegram exchanged with the PLC / robot. Both directions use the same layout for now.
/// Bytes are counted from 1, as in the PLC definition. 2-byte values are big-endian (high byte first).
///
///   Byte 1      state bits: 0 Reset, 1 Ready, 2 Prepare, 3 Scan, 4 Process, 5 Done   (6-7 unused)
///   Byte 2      unused
///   Byte 3-4    error state, see ErrorCode (0 = no error)
///   Byte 5-6    App ID      (unsigned)
///   Byte 7-8    Sensor ID   (unsigned)
///   Byte 9-10   unused
///   Byte 11-16  result X, Y, Z            (signed, 1 count = 0.1 mm)
///   Byte 17-22  result Yaw, Pitch, Roll   (signed, 1 count = 0.01 degree)
constexpr std::size_t kTelegramSize = 22;
using TelegramBytes = std::array<std::uint8_t, kTelegramSize>;

/// Values of byte 1.
enum StateBit : std::uint8_t {
  kNoState = 0,
  kReset = 1 << 0,
  kReady = 1 << 1,
  kPrepare = 1 << 2,   ///< app -> PLC: "Prepared"
  kScan = 1 << 3,      ///< app -> PLC: "Scanned"
  kProcess = 1 << 4,   ///< app -> PLC: processing is running
  kDone = 1 << 5       ///< app -> PLC: processing finished, the result is valid
};
constexpr std::uint8_t kAllStates = 0x3F;

/// Values of byte 3-4, sent by the app together with "no state bit" when a command was refused or failed.
/// The next accepted command clears it.
enum class ErrorCode : std::uint16_t {
  None = 0,
  // sensor
  SensorConnectionError = 101,      ///< the sensor is not connected
  SensorGrabFailed = 102,           ///< the scan returned no data
  SensorIsNotCalibrated = 103,      ///< camera or hand-eye calibration is missing
  // app
  ZeroMeasurementNotPresent = 201,  ///< the App has none, it is not captured, or its file cannot be read
  // system
  AppIDNotFound = 301,
  SensorIDNotFound = 302,
  PrepareFailed = 303,              ///< App, sensor and interface do not belong together, or ZeroMeasurement not usable
  ConnectionLost = 304,             ///< the connection to the PLC / robot broke; sent after reconnecting
  ProcessingFailed = 305,           ///< the wheel was not found in the scan
  InvalidResult = 306,              ///< the pose difference is not a number or does not fit into the telegram
  InvalidCommand = 307              ///< wrong order of commands, or more than one state bit
};

/// "SensorGrabFailed"; "" for None, "unknown error" for a number that is not defined.
const char* errorName(std::uint16_t code);

/// 6D pose difference: millimetres and degrees, R = Rz(yaw) * Ry(pitch) * Rx(roll).
struct PoseDiff {
  double xMm = 0, yMm = 0, zMm = 0;
  double yawDeg = 0, pitchDeg = 0, rollDeg = 0;
};

struct PlcTelegram {
  std::uint8_t state = kNoState;
  std::uint16_t error = 0;
  std::uint16_t appId = 0;
  std::uint16_t sensorId = 0;
  PoseDiff pose;
};

/// True if every value fits its 2 bytes (+-3276.7 mm, +-327.67 degrees) and is a number.
bool fitsTelegram(const PoseDiff& p);

/// Unused bytes and bits are sent as 0. Pose values that do not fit are limited (check fitsTelegram() first).
TelegramBytes encode(const PlcTelegram& t);
/// Unused bytes and bits are ignored.
PlcTelegram decode(const TelegramBytes& b);

}  // namespace wm
