#include "Sensor/SimEnsensoSensor.h"

#include <cmath>

namespace wm {

CloudPtr SimEnsensoSensor::grabCloud() {
  if (!connected_) return nullptr;
  std::lock_guard<std::mutex> grabLock(grabMutex_);
  const SensorParams p = params();
  SimWheelScene scene;
  {
    std::lock_guard<std::mutex> l(sceneMutex_);
    scene = scene_;
  }

  auto cloud = std::make_shared<Cloud>();
  cloud->reserve(kWidth * kHeight);
  std::normal_distribution<double> gauss(0.0, 1.0);

  const double tx = std::tan(kHFov / 2), ty = std::tan(kVFov / 2);
  for (int v = 0; v < kHeight; ++v) {
    for (int u = 0; u < kWidth; ++u) {
      Eigen::Vector3d d((2.0 * u / (kWidth - 1) - 1.0) * tx,
                        (2.0 * v / (kHeight - 1) - 1.0) * ty, 1.0);
      d.normalize();
      auto hit = scene.raycast(d);
      if (!hit) continue;
      const double z = hit->range * d.z();
      const double sigma = kNoiseCoeff * z * z * p.noiseScale;
      const double r = hit->range + sigma * gauss(rng_);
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
