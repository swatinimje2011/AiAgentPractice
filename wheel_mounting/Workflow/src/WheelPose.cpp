#include "Workflow/WheelPose.h"

#include <Eigen/Eigenvalues>
#include <algorithm>
#include <cmath>
#include <complex>
#include <opencv2/imgproc.hpp>
#include <random>
#include <vector>

namespace wm {

namespace {
constexpr double kPlaneTolerance = 0.006;   // [m] distance of a point that still belongs to the plane
constexpr double kMinPlaneShare = 0.10;     // of all points
constexpr double kPixel = 0.0005;           // [m] resolution of the hole image
constexpr double kHoleGap = 0.0026;         // [m] further than this from every point = hole (point spacing is about 2.6 mm)
constexpr int kMaxImageSide = 6000;         // 3 m

using Points = std::vector<Eigen::Vector3d>;
struct Plane {
  Eigen::Vector3d n = Eigen::Vector3d::UnitZ();
  double d = 0;   // n.dot(p) == d
  bool valid = false;
};

Points inliers(const Points& pts, const Plane& pl, bool inside) {
  Points out;
  for (const auto& p : pts)
    if ((std::abs(pl.n.dot(p) - pl.d) <= kPlaneTolerance) == inside) out.push_back(p);
  return out;
}

Plane leastSquares(const Points& pts) {
  Plane pl;
  if (pts.size() < 3) return pl;
  Eigen::Vector3d mean = Eigen::Vector3d::Zero();
  for (const auto& p : pts) mean += p;
  mean /= static_cast<double>(pts.size());
  Eigen::Matrix3d cov = Eigen::Matrix3d::Zero();
  for (const auto& p : pts) cov += (p - mean) * (p - mean).transpose();
  pl.n = Eigen::SelfAdjointEigenSolver<Eigen::Matrix3d>(cov).eigenvectors().col(0);
  if (pl.n.z() < 0) pl.n = -pl.n;
  pl.d = pl.n.dot(mean);
  pl.valid = true;
  return pl;
}

/// Largest plane that roughly faces the sensor (RANSAC + least squares).
Plane findPlane(const Points& pts, std::size_t minPoints) {
  Plane best;
  if (pts.size() < 3) return best;
  std::mt19937 rng(7);   // fixed seed: the same scan always gives the same result
  std::uniform_int_distribution<std::size_t> pick(0, pts.size() - 1);
  const std::size_t stride = std::max<std::size_t>(1, pts.size() / 3000);
  std::size_t bestCount = 0;
  for (int i = 0; i < 200; ++i) {
    const auto &a = pts[pick(rng)], &b = pts[pick(rng)], &c = pts[pick(rng)];
    Eigen::Vector3d n = (b - a).cross(c - a);
    if (n.norm() < 1e-4) continue;   // points too close together / on one line
    n.normalize();
    if (n.z() < 0) n = -n;
    if (n.z() < 0.7) continue;       // more than 45 degrees off the viewing direction
    const double d = n.dot(a);
    std::size_t count = 0;
    for (std::size_t k = 0; k < pts.size(); k += stride)
      if (std::abs(n.dot(pts[k]) - d) <= kPlaneTolerance) ++count;
    if (count > bestCount) { bestCount = count; best = {n, d, true}; }
  }
  if (!best.valid) return best;
  for (int i = 0; i < 3; ++i) {
    const Points in = inliers(pts, best, true);
    if (in.size() < minPoints) return {};
    best = leastSquares(in);
  }
  return best;
}

/// Axes of a wheel with this normal and no turn on its axle.
Eigen::Matrix3d baseFrame(const Eigen::Vector3d& n) {
  return Eigen::Quaterniond::FromTwoVectors(Eigen::Vector3d::UnitZ(), n).toRotationMatrix();
}

WheelPose failed(const std::string& why) {
  WheelPose w;
  w.error = why;
  return w;
}
}  // namespace

WheelPose measureWheel(const pcl::PointCloud<pcl::PointXYZ>& cloud, const WheelData& wheel) {
  Points pts;
  pts.reserve(cloud.size());
  for (const auto& p : cloud)
    if (std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z)) pts.emplace_back(p.x, p.y, p.z);
  const auto minPoints = std::max<std::size_t>(500, static_cast<std::size_t>(kMinPlaneShare * pts.size()));

  // The wheel face is the nearer one of the two largest planes (the other one is the car body).
  Plane face = findPlane(pts, minPoints);
  if (!face.valid) return failed("no wheel face found in the scan");
  if (const Plane other = findPlane(inliers(pts, face, false), minPoints);
      other.valid && other.d / other.n.z() < face.d / face.n.z())   // distance along the viewing direction
    face = other;

  // Look at the wheel face from the front and find the holes: spots without any point nearby.
  const Eigen::Matrix3d base = baseFrame(face.n);
  std::vector<Eigen::Vector2d> flat;
  Eigen::Vector2d lo(1e9, 1e9), hi(-1e9, -1e9);
  for (const auto& p : inliers(pts, face, true)) {
    const Eigen::Vector2d q = (base.transpose() * p).head<2>();
    flat.push_back(q);
    lo = lo.cwiseMin(q);
    hi = hi.cwiseMax(q);
  }
  constexpr double kMargin = 0.02;
  lo.array() -= kMargin;
  hi.array() += kMargin;
  const int cols = static_cast<int>((hi.x() - lo.x()) / kPixel) + 1, rows = static_cast<int>((hi.y() - lo.y()) / kPixel) + 1;
  if (cols > kMaxImageSide || rows > kMaxImageSide) return failed("the scanned surface is too large for a wheel");
  cv::Mat empty(rows, cols, CV_8U, cv::Scalar(255));
  for (const auto& q : flat)
    empty.at<uchar>(static_cast<int>((q.y() - lo.y()) / kPixel), static_cast<int>((q.x() - lo.x()) / kPixel)) = 0;
  cv::Mat dist, labels, stats, centroids;
  cv::distanceTransform(empty, dist, cv::DIST_L2, cv::DIST_MASK_PRECISE);
  const cv::Mat holes = dist > kHoleGap / kPixel;
  const int n = cv::connectedComponentsWithStats(holes, labels, stats, centroids, 8, CV_32S);

  struct Hole { Eigen::Vector2d c; double radius; };
  std::vector<Hole> found;
  for (int i = 1; i < n; ++i) {
    if (stats.at<int>(i, cv::CC_STAT_LEFT) == 0) continue;   // the area around the wheel, not a hole
    const double area = stats.at<int>(i, cv::CC_STAT_AREA) * kPixel * kPixel;
    found.push_back({Eigen::Vector2d(centroids.at<double>(i, 0) + 0.5, centroids.at<double>(i, 1) + 0.5) * kPixel + lo,
                     std::sqrt(area / M_PI) + kHoleGap});   // + the rim lost by the gap test
  }

  // Centre bore: right size, and the right number of bolt holes of the right size around it.
  const double boreR = wheel.centreBoreMm / 2000, boltR = wheel.boltHoleDiameterMm / 2000, circleR = wheel.boltCirclePcdMm / 2000;
  bool sawBore = false;
  std::size_t mostBolts = 0;
  for (const auto& bore : found) {
    if (std::abs(bore.radius - boreR) > 0.004) continue;
    sawBore = true;
    std::vector<double> angles;
    for (const auto& h : found)
      if (std::abs(h.radius - boltR) < 0.003 && std::abs((h.c - bore.c).norm() - circleR) < 0.004)
        angles.push_back(std::atan2(h.c.y() - bore.c.y(), h.c.x() - bore.c.x()));
    mostBolts = std::max(mostBolts, angles.size());
    if (static_cast<int>(angles.size()) != wheel.boltCount) continue;
    std::complex<double> sum(0, 0);   // every hole gives the same direction once multiplied by the bolt count
    for (double a : angles) sum += std::polar(1.0, a * wheel.boltCount);
    if (std::abs(sum) < 0.9 * wheel.boltCount) continue;   // not evenly spaced

    WheelPose w;
    w.centre = base * Eigen::Vector3d(bore.c.x(), bore.c.y(), face.d);
    w.normal = face.n;
    w.angle = std::arg(sum) / wheel.boltCount;
    w.boltCount = wheel.boltCount;
    return w;
  }
  if (!sawBore) return failed("the centre bore was not found");
  return failed("only " + std::to_string(mostBolts) + " of " + std::to_string(wheel.boltCount) + " bolt holes match the Wheel Data");
}

PoseDiff poseDifference(const WheelPose& ref, const WheelPose& scan) {
  constexpr double kDeg = 180.0 / M_PI;
  double turn = scan.angle - ref.angle;
  if (ref.boltCount > 0) turn = std::remainder(turn, 2 * M_PI / ref.boltCount);
  const auto z = [](double a) { return Eigen::AngleAxisd(a, Eigen::Vector3d::UnitZ()).toRotationMatrix(); };
  const Eigen::Matrix3d r = baseFrame(scan.normal) * z(ref.angle + turn) * (baseFrame(ref.normal) * z(ref.angle)).transpose();
  const Eigen::Vector3d t = (scan.centre - ref.centre) * 1000.0;

  PoseDiff d;
  d.xMm = t.x();
  d.yMm = t.y();
  d.zMm = t.z();
  d.yawDeg = std::atan2(r(1, 0), r(0, 0)) * kDeg;
  d.pitchDeg = std::asin(std::clamp(-r(2, 0), -1.0, 1.0)) * kDeg;
  d.rollDeg = std::atan2(r(2, 1), r(2, 2)) * kDeg;
  return d;
}

}  // namespace wm
