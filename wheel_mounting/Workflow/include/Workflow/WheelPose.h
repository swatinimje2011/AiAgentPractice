#pragma once
#include <pcl/point_cloud.h>
#include <pcl/point_types.h>

#include <Eigen/Geometry>
#include <string>

#include "Communication/PlcTelegram.h"   // PoseDiff
#include "Model/WheelData.h"

namespace wm {

/// Where a wheel is in the sensor frame.
struct WheelPose {
  Eigen::Vector3d centre = Eigen::Vector3d::Zero();   ///< centre bore on the wheel face [m]
  Eigen::Vector3d normal = Eigen::Vector3d::UnitZ();  ///< wheel axis, pointing away from the sensor
  double angle = 0;      ///< bolt pattern angle about the axis [rad]; only known modulo 2*pi / boltCount
  int boltCount = 0;
  std::string error;     ///< why the wheel could not be measured; empty = ok
  bool ok() const { return error.empty(); }
};

/// Finds the wheel in one scan: plane of the wheel face, centre bore, bolt holes.
/// The Wheel Data tells which holes to look for.
WheelPose measureWheel(const pcl::PointCloud<pcl::PointXYZ>& cloud, const WheelData& wheel);

/// Movement that takes the reference wheel to the scanned one, in sensor axes (translation of the wheel centre,
/// rotation about it). All bolt holes look alike, so the turn on the axle is the smallest one that fits:
/// within +-180 / boltCount degrees.
PoseDiff poseDifference(const WheelPose& reference, const WheelPose& scanned);

}  // namespace wm
