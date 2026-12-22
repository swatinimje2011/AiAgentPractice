#pragma once
#include <atomic>
#include <random>

#include "Sensor/ISensor.h"
#include "Sensor/SimWheelScene.h"

namespace wm {

/// Simulated 3D LiDAR: fixed vertical rings x azimuth steps, constant range noise.
/// Mounted looking at the wheel, so only a forward sector is scanned.
class SimLidarSensor : public ISensor {
 public:
  std::string id() const override { return "sim_lidar"; }
  std::string displayName() const override { return "Simulated 3D LiDAR"; }
  std::string description() const override {
    return "32-ring LiDAR model: sparse ring pattern, range 0.2-30 m, ~1 cm range noise.";
  }

  std::string namePrefix() const override { return "LiDAR"; }
  std::string serialPrefix() const override { return "LDR"; }

  bool connect() override { connected_ = true; return true; }
  void disconnect() override { connected_ = false; }
  bool isConnected() const override { return connected_; }
  CloudPtr grabCloud() override;

 private:
  std::atomic<bool> connected_{false};  // read by the acquisition thread
  SimWheelScene scene_;
  std::mt19937 rng_{7};

  static constexpr int kRings = 32, kAzimuthSteps = 360;
  static constexpr double kVFovDeg = 40.0;   // +-20 deg
  static constexpr double kHFovDeg = 60.0;   // +-30 deg forward sector
  static constexpr double kMinRange = 0.2, kMaxRange = 30.0;
  static constexpr double kNoiseSigma = 0.01;  // m at scale 1
};

}  // namespace wm
