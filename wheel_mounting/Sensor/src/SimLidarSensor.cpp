#include "Sensor/SimLidarSensor.h"

#include <cmath>

namespace wm {

CloudPtr SimLidarSensor::grabCloud() {
  if (!connected_) return nullptr;
  const SensorParams p = params();

  auto cloud = std::make_shared<Cloud>();
  std::normal_distribution<double> gauss(0.0, 1.0);
  const double deg = M_PI / 180.0;

  for (int ring = 0; ring < kRings; ++ring) {
    const double el = (-kVFovDeg / 2 + kVFovDeg * ring / (kRings - 1)) * deg;
    for (int a = 0; a < kAzimuthSteps; ++a) {
      const double az = (-kHFovDeg / 2 + kHFovDeg * a / (kAzimuthSteps - 1)) * deg;
      // x right, y down, z forward
      const Eigen::Vector3d d(std::sin(az) * std::cos(el), -std::sin(el),
                              std::cos(az) * std::cos(el));
      auto hit = scene_.raycast(d);
      if (!hit) continue;
      const double r = hit->range + kNoiseSigma * p.noiseScale * gauss(rng_);
      if (r < kMinRange || r > kMaxRange) continue;
      const Eigen::Vector3d pt = d * r;
      cloud->push_back(pcl::PointXYZ(pt.x(), pt.y(), pt.z()));
    }
  }
  cloud->width = static_cast<uint32_t>(cloud->size());
  cloud->height = 1;
  cloud->is_dense = true;
  return cloud;
}

}  // namespace wm
