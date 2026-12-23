#pragma once
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include <mutex>
#include <string>

#include "Sensor/WheelSpec.h"

namespace wm {

using Cloud = pcl::PointCloud<pcl::PointXYZ>;
using CloudPtr = Cloud::Ptr;

/// User-tunable settings shared by all sensors.
struct SensorParams {
  double rateHz = 5.0;      ///< acquisition rate
  double noiseScale = 1.0;  ///< multiplier on the sensor's nominal noise model
};

/// Abstract sensor. A real driver (Ensenso SDK, ROS 2 subscriber, ...) implements
/// the same interface, so the GUI never needs to change.
class ISensor {
 public:
  virtual ~ISensor() = default;

  virtual std::string id() const = 0;           ///< stable key, e.g. "sim_ensenso"
  virtual std::string displayName() const = 0;  ///< shown in the GUI
  virtual std::string description() const = 0;
  virtual std::string namePrefix() const = 0;    ///< suggested names: <prefix>_1, <prefix>_2, ...
  virtual std::string serialPrefix() const = 0;  ///< e.g. "ENS"; serial = prefix-000001
  /// True for sensors that are mounted on the robot and need camera + hand-eye calibration (Ensenso).
  virtual bool supportsCalibration() const { return false; }

  /// User-given instance name (unique per SensorManager) and assigned serial number.
  std::string name() const { std::lock_guard<std::mutex> l(m_); return name_; }
  void setName(std::string n) { std::lock_guard<std::mutex> l(m_); name_ = std::move(n); }
  std::string serialNumber() const { std::lock_guard<std::mutex> l(m_); return serial_; }
  void setSerialNumber(std::string s) { std::lock_guard<std::mutex> l(m_); serial_ = std::move(s); }
  /// Sensor ID: a whole number >= 1, unique per SensorManager, never reused (0 = not assigned yet).
  /// setSensorId ignores values below 1, so a sensor never carries a zero or negative ID.
  int sensorId() const { std::lock_guard<std::mutex> l(m_); return sensorId_; }
  void setSensorId(int id) { if (id >= 1) { std::lock_guard<std::mutex> l(m_); sensorId_ = id; } }

  /// Calibration result stored with the sensor as opaque JSON text (the Calibration module writes/reads it).
  /// Empty = not calibrated.
  std::string calibrationJson() const { std::lock_guard<std::mutex> l(m_); return calibration_; }
  void setCalibrationJson(std::string j) { std::lock_guard<std::mutex> l(m_); calibration_ = std::move(j); }

  /// Tells a simulated sensor which wheel is in front of it. Real sensors ignore it (they see the real wheel).
  virtual void setWheelUnderTest(const WheelSpec&) {}
  /// Moves the simulated wheel away from its nominal place (default = nominal). Real sensors ignore it.
  virtual void setWheelOffset(const WheelOffset&) {}

  virtual bool connect() = 0;
  virtual void disconnect() = 0;
  virtual bool isConnected() const = 0;

  /// Blocking acquisition of one frame. Returns nullptr if not connected.
  virtual CloudPtr grabCloud() = 0;

  SensorParams params() const {
    std::lock_guard<std::mutex> l(m_);
    return p_;
  }
  void setParams(const SensorParams& p) {
    std::lock_guard<std::mutex> l(m_);
    p_ = p;
  }

 private:
  mutable std::mutex m_;
  SensorParams p_;
  std::string name_, serial_, calibration_;
  int sensorId_ = 0;
};

}  // namespace wm
