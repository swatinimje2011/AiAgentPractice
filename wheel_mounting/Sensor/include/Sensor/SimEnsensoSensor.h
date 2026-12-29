#pragma once
#include <atomic>
#include <mutex>
#include <random>

#include "Sensor/ISensor.h"
#include "Sensor/SimWheelScene.h"

namespace wm {

/// Simulated IDS Ensenso N-series style stereo camera: dense pinhole grid,
/// depth noise growing with z^2 (typical for stereo triangulation).
/// Note: IDS offers no downloadable sample data; this is our own model.
class SimEnsensoSensor : public ISensor {
 public:
  std::string id() const override { return "sim_ensenso"; }
  std::string displayName() const override { return "Simulated IDS Ensenso N"; }
  std::string description() const override {
    return "Stereo 3D camera model: dense organized cloud, range 0.3-1.5 m, noise ~ z^2.";
  }

  bool supportsCalibration() const override { return true; }  // mounted on the robot flange
  std::string namePrefix() const override { return "Ensenso"; }
  std::string serialPrefix() const override { return "ENS"; }

  void setWheelUnderTest(const WheelSpec& s) override {
    std::lock_guard<std::mutex> l(sceneMutex_);   // the acquisition thread may be grabbing right now
    scene_.apply(s);
  }

  void setWheelOffset(const WheelOffset& o) override {
    std::lock_guard<std::mutex> l(sceneMutex_);
    scene_.setOffset(o);
  }

  bool connect() override { connected_ = true; return true; }
  void disconnect() override { connected_ = false; }
  bool isConnected() const override { return connected_; }
  CloudPtr grabCloud() override;

 private:
  std::atomic<bool> connected_{false};  // read by the acquisition thread
  std::mutex sceneMutex_;
  SimWheelScene scene_;
  std::mutex grabMutex_;                 // Live View and the PLC workflow may grab at the same time
  std::mt19937 rng_{42};

  // Reduced from 1280x1024 so the software preview stays fluid.
  static constexpr int kWidth = 320, kHeight = 256;
  static constexpr double kHFov = 0.95, kVFov = 0.80;  // rad
  static constexpr double kMinRange = 0.3, kMaxRange = 1.5;
  static constexpr double kNoiseCoeff = 0.0015;  // sigma = k * z^2 [m] at scale 1
};

}  // namespace wm
