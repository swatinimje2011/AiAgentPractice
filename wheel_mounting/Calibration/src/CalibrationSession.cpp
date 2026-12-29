#include "Calibration/CalibrationSession.h"

#include <opencv2/calib3d.hpp>
#include <opencv2/core.hpp>
#include <opencv2/imgcodecs.hpp>
#include <opencv2/imgproc.hpp>
#include <nlohmann/json.hpp>
#include <filesystem>
#include <fstream>
#include <random>

namespace wm {

namespace {

using Mat4 = cv::Matx44d;
using Mat3 = cv::Matx33d;
using Vec3 = cv::Vec3d;
using Dist = cv::Vec<double, 5>;

constexpr double kDeg = CV_PI / 180.0;

// ---------- small transform helpers ----------
Mat3 rotX(double a) { return Mat3(1, 0, 0, 0, std::cos(a), -std::sin(a), 0, std::sin(a), std::cos(a)); }
Mat3 rotY(double a) { return Mat3(std::cos(a), 0, std::sin(a), 0, 1, 0, -std::sin(a), 0, std::cos(a)); }
Mat3 rotZ(double a) { return Mat3(std::cos(a), -std::sin(a), 0, std::sin(a), std::cos(a), 0, 0, 0, 1); }

Mat4 makeT(const Mat3& R, const Vec3& t) {
  return Mat4(R(0, 0), R(0, 1), R(0, 2), t[0], R(1, 0), R(1, 1), R(1, 2), t[1], R(2, 0), R(2, 1), R(2, 2), t[2], 0, 0, 0, 1);
}
Mat3 rotOf(const Mat4& T) { return Mat3(T(0, 0), T(0, 1), T(0, 2), T(1, 0), T(1, 1), T(1, 2), T(2, 0), T(2, 1), T(2, 2)); }
Vec3 transOf(const Mat4& T) { return Vec3(T(0, 3), T(1, 3), T(2, 3)); }
Mat4 inverse(const Mat4& T) {
  const Mat3 Rt = rotOf(T).t();
  return makeT(Rt, -(Rt * transOf(T)));
}
Vec3 rodrigues(const Mat3& R) {
  Vec3 r;
  cv::Rodrigues(R, r);
  return r;
}
Mat3 rodrigues(const Vec3& r) {
  Mat3 R;
  cv::Rodrigues(r, R);
  return R;
}
double angleBetween(const Mat3& A, const Mat3& B) {  // rotation angle of A^T B [deg]
  return cv::norm(rodrigues(Mat3(A.t() * B))) / kDeg;
}

/// Camera at `pos` looking at `target`, rolled by `roll` about its optical axis. Returns base<-camera.
Mat4 lookAt(const Vec3& pos, const Vec3& target, double roll) {
  const Vec3 z = cv::normalize(Vec3(target - pos));
  Vec3 x0 = z.cross(Vec3(0, 1, 0)).dot(z.cross(Vec3(0, 1, 0))) > 1e-9 ? cv::normalize(Vec3(Vec3(0, 1, 0).cross(z)))
                                                                       : Vec3(1, 0, 0);
  const Vec3 y0 = z.cross(x0);
  const Vec3 x = std::cos(roll) * x0 + std::sin(roll) * y0;
  const Vec3 y = -std::sin(roll) * x0 + std::cos(roll) * y0;
  Mat3 R(x[0], y[0], z[0], x[1], y[1], z[1], x[2], y[2], z[2]);
  return makeT(R, pos);
}

template <size_t N>
std::array<double, N> toArray(const cv::Mat& m) {
  std::array<double, N> a{};
  cv::Mat d;
  m.convertTo(d, CV_64F);
  for (size_t i = 0; i < N; ++i) a[i] = d.at<double>(static_cast<int>(i));
  return a;
}

}  // namespace

// ======================================================================
struct CalibrationSession::Impl {
  // ----- simulated hardware (ground truth; the calibration must rediscover it) -----
  const cv::Size imageSize{1280, 1024};                       // Ensenso N35-class sensor
  const Mat3 KL{1240, 0, 640, 0, 1240, 512, 0, 0, 1};
  const Mat3 KR{1236, 0, 642, 0, 1236, 509, 0, 0, 1};
  const Dist distL{-0.12, 0.05, 0.0005, -0.0004, 0.0};
  const Dist distR{-0.10, 0.04, -0.0003, 0.0004, 0.0};
  const Mat4 rightFromLeft = makeT(rotY(0.008), Vec3(-0.100, 0.0004, 0.0006));   // 100 mm baseline
  const Mat4 flangeFromCameraTrue =                                                // where the camera really sits
      makeT(rotZ(90 * kDeg) * rotX(-4 * kDeg) * rotY(3 * kDeg), Vec3(0.045, -0.070, 0.110));
  const Mat4 baseFromPlate = makeT(Mat3::eye(), Vec3(0.60, 0.10, 0.0));            // plate lies on the table
  static constexpr double kPixelNoise = 0.25;     // detection noise [px]
  static constexpr double kRobotPosNoise = 0.0001; // robot repeatability [m]
  static constexpr double kRobotRotNoise = 0.01 * kDeg;

  // calibration plate: circle grid
  static constexpr int kCols = 9, kRows = 7;
  static constexpr double kSpacing = 0.03, kDotRadius = 0.009;
  std::vector<cv::Point3f> plate;

  std::mt19937 rng;
  double uni(double a, double b) { return std::uniform_real_distribution<double>(a, b)(rng); }
  double gauss(double s) { return std::normal_distribution<double>(0.0, s)(rng); }

  // ----- collected data -----
  std::vector<std::vector<cv::Point3f>> objViews;
  std::vector<std::vector<cv::Point2f>> imgLeft, imgRight;
  std::vector<Mat4> baseFromFlange;      // robot-reported flange poses
  std::vector<Mat4> cameraFromPlate;     // measured by the camera (solvePnP with the calibrated intrinsics)

  CameraCalibration cam;
  HandEyeCalibration he;
  std::string message;

  explicit Impl(unsigned seed) : rng(seed) {
    for (int r = 0; r < kRows; ++r)
      for (int c = 0; c < kCols; ++c)
        plate.emplace_back(static_cast<float>((c - (kCols - 1) / 2.0) * kSpacing),
                           static_cast<float>((r - (kRows - 1) / 2.0) * kSpacing), 0.f);
  }

  // ----- projection -----
  std::vector<cv::Point2f> project(const std::vector<cv::Point3f>& pts, const Mat4& camFromObj, const Mat3& K,
                                   const Dist& d) const {
    std::vector<cv::Point2f> out;
    cv::projectPoints(pts, rodrigues(rotOf(camFromObj)), transOf(camFromObj), K, d, out);
    return out;
  }
  bool plateVisible(const Mat4& camFromPlate, const Mat3& K, const Dist& d) const {
    if (transOf(camFromPlate)[2] < 0.3) return false;
    const double hx = (kCols - 1) / 2.0 * kSpacing + 0.02, hy = (kRows - 1) / 2.0 * kSpacing + 0.02;
    std::vector<cv::Point3f> pts = {{float(-hx), float(-hy), 0}, {float(hx), float(-hy), 0},
                                    {float(hx), float(hy), 0},   {float(-hx), float(hy), 0}};
    for (const auto& p : project(pts, camFromPlate, K, d))
      if (p.x < 30 || p.y < 30 || p.x > imageSize.width - 30 || p.y > imageSize.height - 30) return false;
    return true;
  }
  std::vector<cv::Point2f> detect(const Mat4& camFromPlate, const Mat3& K, const Dist& d) {
    auto p = project(plate, camFromPlate, K, d);
    for (auto& q : p) {
      q.x += static_cast<float>(gauss(kPixelNoise));
      q.y += static_cast<float>(gauss(kPixelNoise));
    }
    return p;
  }

  // ----- pictures of what a camera sees -----
  /// Raw full-resolution image of the plate as seen by a camera (no overlay).
  cv::Mat drawScene(const Mat4& camFromPlate, const Mat3& K, const Dist& d) const {
    cv::Mat img(imageSize, CV_8UC3, cv::Scalar(58, 54, 50));
    const double hx = (kCols - 1) / 2.0 * kSpacing + 0.02, hy = (kRows - 1) / 2.0 * kSpacing + 0.02;
    std::vector<cv::Point3f> corners = {{float(-hx), float(-hy), 0}, {float(hx), float(-hy), 0},
                                        {float(hx), float(hy), 0},   {float(-hx), float(hy), 0}};
    std::vector<cv::Point> poly;
    for (const auto& p : project(corners, camFromPlate, K, d)) poly.emplace_back(cvRound(p.x), cvRound(p.y));
    cv::fillConvexPoly(img, poly, cv::Scalar(225, 225, 225), cv::LINE_AA);

    for (const auto& c : plate) {  // dots: project their outline so tilted views show ellipses
      std::vector<cv::Point3f> ring;
      for (int k = 0; k < 20; ++k)
        ring.emplace_back(c.x + float(kDotRadius * std::cos(k * CV_PI / 10)),
                          c.y + float(kDotRadius * std::sin(k * CV_PI / 10)), 0.f);
      std::vector<cv::Point> dot;
      for (const auto& p : project(ring, camFromPlate, K, d)) dot.emplace_back(cvRound(p.x), cvRound(p.y));
      cv::fillConvexPoly(img, dot, cv::Scalar(25, 25, 25), cv::LINE_AA);
    }
    return img;
  }

  /// Left-camera picture for the GUI: scene + detected pattern (green rings and grid lines, like NxView), downscaled.
  RgbImage render(const Mat4& camFromPlate, const std::vector<cv::Point2f>& detected) const {
    cv::Mat img = drawScene(camFromPlate, KL, distL);
    for (int r = 0; r < kRows; ++r)
      for (int c = 0; c < kCols; ++c) {
        const cv::Point2f p = detected[r * kCols + c];
        cv::circle(img, p, 9, cv::Scalar(60, 220, 60), 2, cv::LINE_AA);
        if (c + 1 < kCols) cv::line(img, p, detected[r * kCols + c + 1], cv::Scalar(230, 200, 40), 1, cv::LINE_AA);
        if (r + 1 < kRows) cv::line(img, p, detected[(r + 1) * kCols + c], cv::Scalar(230, 200, 40), 1, cv::LINE_AA);
      }
    cv::Mat small, rgb;
    cv::resize(img, small, cv::Size(640, 512), 0, 0, cv::INTER_AREA);
    cv::cvtColor(small, rgb, cv::COLOR_BGR2RGB);
    RgbImage out;
    out.width = rgb.cols;
    out.height = rgb.rows;
    out.data.assign(rgb.data, rgb.data + rgb.total() * 3);
    return out;
  }

  // ----- optional image files -----
  std::string imageDir;
  static std::string num(int n) {
    char b[16];
    std::snprintf(b, sizeof b, "%02d", n);
    return b;
  }
  void writeImage(const std::string& sub, const std::string& file, const cv::Mat& img) const {
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(imageDir) / sub, ec);
    cv::imwrite((fs::path(imageDir) / sub / file).string(), img);
  }
  void writePoseCsv() const {  // all robot-reported flange poses captured so far (4x4, row-major, metres)
    namespace fs = std::filesystem;
    std::error_code ec;
    fs::create_directories(fs::path(imageDir) / "hand_eye", ec);
    std::ofstream out(fs::path(imageDir) / "hand_eye" / "robot_poses.csv");
    out << "pose,image";
    for (int r = 0; r < 4; ++r)
      for (int c = 0; c < 4; ++c) out << ",base_T_flange_" << r << c;
    out << "\n";
    for (size_t i = 0; i < baseFromFlange.size(); ++i) {
      out << i + 1 << ",pose_" << num(static_cast<int>(i) + 1) << ".png";
      for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c) out << "," << baseFromFlange[i](r, c);
      out << "\n";
    }
  }

  // ----- random poses -----
  /// Plate pose in the left-camera frame, fully visible in both cameras, with a good variety of tilts.
  bool sampleIntrinsicPose(Mat4& leftFromPlate) {
    for (int i = 0; i < 500; ++i) {
      const Mat3 R = rotX(uni(-35, 35) * kDeg) * rotY(uni(-35, 35) * kDeg) * rotZ(uni(-25, 25) * kDeg);
      const Mat4 T = makeT(R, Vec3(uni(-0.12, 0.12), uni(-0.08, 0.08), uni(0.6, 0.95)));
      if (plateVisible(T, KL, distL) && plateVisible(rightFromLeft * T, KR, distR)) {
        leftFromPlate = T;
        return true;
      }
    }
    return false;
  }
  /// Simulated robot: flange pose (base<-flange) such that the camera looks at the plate from a varied position.
  bool sampleRobotPose(Mat4& baseFromFlangeTrue, Mat4& camFromPlateTrue) {
    const Vec3 plateCenter = transOf(baseFromPlate);
    for (int i = 0; i < 500; ++i) {
      const Vec3 pos = plateCenter + Vec3(uni(-0.30, 0.30), uni(-0.30, 0.30), uni(0.50, 0.90));
      const Vec3 target = plateCenter + Vec3(uni(-0.03, 0.03), uni(-0.03, 0.03), 0);
      const Mat4 baseFromCam = lookAt(pos, target, uni(-50, 50) * kDeg);
      const Mat4 camFromPlate = inverse(baseFromCam) * baseFromPlate;
      if (!plateVisible(camFromPlate, KL, distL)) continue;
      baseFromFlangeTrue = baseFromCam * inverse(flangeFromCameraTrue);
      camFromPlateTrue = camFromPlate;
      return true;
    }
    return false;
  }

  void clearHandEye() {
    baseFromFlange.clear();
    cameraFromPlate.clear();
    he = HandEyeCalibration{};
  }
};

// ======================================================================

CalibrationSession::CalibrationSession(unsigned seed) : impl_(std::make_unique<Impl>(seed)) {}
CalibrationSession::~CalibrationSession() = default;

const CameraCalibration& CalibrationSession::camera() const { return impl_->cam; }
const HandEyeCalibration& CalibrationSession::handEye() const { return impl_->he; }
std::string CalibrationSession::lastMessage() const { return impl_->message; }
int CalibrationSession::cameraViewCount() const { return static_cast<int>(impl_->imgLeft.size()); }
int CalibrationSession::handEyePoseCount() const { return static_cast<int>(impl_->baseFromFlange.size()); }

void CalibrationSession::resetAll() {
  resetCameraViews();
  impl_->clearHandEye();
  impl_->cam = CameraCalibration{};
  impl_->message = "Calibration discarded - start again with step 1";
}

void CalibrationSession::resetCameraViews() {
  impl_->objViews.clear();
  impl_->imgLeft.clear();
  impl_->imgRight.clear();
  impl_->message = "Camera views cleared";
}
void CalibrationSession::resetHandEyePoses() {
  impl_->clearHandEye();
  impl_->message = "Robot poses cleared";
}

void CalibrationSession::setImageDirectory(const std::string& dir) { impl_->imageDir = dir; }

bool CalibrationSession::writePlateImage(const std::string& dir) {
  namespace fs = std::filesystem;
  std::error_code ec;
  fs::create_directories(dir, ec);
  constexpr double pxPerMm = 5.0;
  const double hx = ((Impl::kCols - 1) / 2.0 * Impl::kSpacing + 0.02) * 1000, hy = ((Impl::kRows - 1) / 2.0 * Impl::kSpacing + 0.02) * 1000;
  cv::Mat img(cvRound(2 * hy * pxPerMm), cvRound(2 * hx * pxPerMm), CV_8UC1, cv::Scalar(255));
  for (int r = 0; r < Impl::kRows; ++r)
    for (int c = 0; c < Impl::kCols; ++c) {
      const double x = ((c - (Impl::kCols - 1) / 2.0) * Impl::kSpacing * 1000 + hx) * pxPerMm;
      const double y = ((r - (Impl::kRows - 1) / 2.0) * Impl::kSpacing * 1000 + hy) * pxPerMm;
      cv::circle(img, cv::Point2d(x, y), cvRound(Impl::kDotRadius * 1000 * pxPerMm), cv::Scalar(0), cv::FILLED, cv::LINE_AA);
    }
  if (!cv::imwrite((fs::path(dir) / "calibration_plate.png").string(), img)) return false;
  std::ofstream txt(fs::path(dir) / "calibration_plate.txt");
  txt << "Calibration plate (symmetric circle grid)\n"
      << "Circles: " << Impl::kCols << " x " << Impl::kRows << "\n"
      << "Circle spacing: " << Impl::kSpacing * 1000 << " mm\n"
      << "Circle diameter: " << Impl::kDotRadius * 2000 << " mm\n"
      << "Plate size: " << 2 * hx << " x " << 2 * hy << " mm\n"
      << "Image resolution: " << pxPerMm << " px/mm - print at 100% scale, glue to a flat rigid board.\n";
  return static_cast<bool>(txt);
}

// ---------- step 1 ----------

CaptureResult CalibrationSession::captureCameraView() {
  auto& m = *impl_;
  CaptureResult r;
  Mat4 T;
  if (!m.sampleIntrinsicPose(T)) {
    r.message = m.message = "Could not place the calibration plate in view of both cameras.";
    return r;
  }
  auto left = m.detect(T, m.KL, m.distL);
  auto right = m.detect(m.rightFromLeft * T, m.KR, m.distR);
  m.objViews.push_back(m.plate);
  m.imgLeft.push_back(left);
  m.imgRight.push_back(right);

  r.ok = true;
  r.count = cameraViewCount();
  r.image = m.render(T, left);
  if (!m.imageDir.empty()) {
    m.writeImage("camera_views", "view_" + Impl::num(r.count) + "_left.png", m.drawScene(T, m.KL, m.distL));
    m.writeImage("camera_views", "view_" + Impl::num(r.count) + "_right.png",
                 m.drawScene(m.rightFromLeft * T, m.KR, m.distR));
  }
  r.message = m.message = "Pattern found in both cameras (view " + std::to_string(r.count) + ")";
  return r;
}

CameraCalibration CalibrationSession::calibrateCamera() {
  auto& m = *impl_;
  if (cameraViewCount() < kMinCameraViews) {
    m.message = "Need at least " + std::to_string(kMinCameraViews) + " views (have " + std::to_string(cameraViewCount()) + ").";
    return CameraCalibration{};
  }
  try {
    cv::Mat KL = cv::Mat::eye(3, 3, CV_64F), KR = cv::Mat::eye(3, 3, CV_64F), dL, dR, rv, tv;
    const int flags = cv::CALIB_FIX_K3;
    const double rmsL = cv::calibrateCamera(m.objViews, m.imgLeft, m.imageSize, KL, dL, rv, tv, flags);
    const double rmsR = cv::calibrateCamera(m.objViews, m.imgRight, m.imageSize, KR, dR, rv, tv, flags);

    cv::Mat R, T, E, F;
    const double rmsS = cv::stereoCalibrate(m.objViews, m.imgLeft, m.imgRight, KL, dL, KR, dR, m.imageSize, R, T, E, F,
                                            cv::CALIB_FIX_INTRINSIC);
    CameraCalibration c;
    c.valid = true;
    c.fxL = KL.at<double>(0, 0); c.fyL = KL.at<double>(1, 1); c.cxL = KL.at<double>(0, 2); c.cyL = KL.at<double>(1, 2);
    c.fxR = KR.at<double>(0, 0); c.fyR = KR.at<double>(1, 1); c.cxR = KR.at<double>(0, 2); c.cyR = KR.at<double>(1, 2);
    for (int i = 0; i < 5; ++i) {
      c.distL[i] = i < dL.total() ? dL.at<double>(i) : 0.0;
      c.distR[i] = i < dR.total() ? dR.at<double>(i) : 0.0;
    }
    c.rotRL = toArray<9>(R.reshape(1, 9));
    c.transRL = toArray<3>(T);
    c.baseline = cv::norm(T);
    c.rmsLeft = rmsL; c.rmsRight = rmsR; c.rmsStereo = rmsS;
    c.views = cameraViewCount();

    m.cam = c;
    m.clearHandEye();  // old robot poses were measured with the old intrinsics
    m.message = "Camera calibrated: reprojection error " + std::to_string(rmsS).substr(0, 5) + " px";
    return c;
  } catch (const cv::Exception& e) {
    m.message = std::string("Camera calibration failed: ") + e.what();
    return CameraCalibration{};
  }
}

// ---------- step 2 ----------

CaptureResult CalibrationSession::captureRobotPose() {
  auto& m = *impl_;
  CaptureResult r;
  if (!m.cam.valid) {
    r.message = m.message = "Calibrate the camera first (step 1).";
    return r;
  }
  Mat4 flangeTrue, camFromPlateTrue;
  if (!m.sampleRobotPose(flangeTrue, camFromPlateTrue)) {
    r.message = m.message = "No robot pose found that shows the plate to the camera.";
    return r;
  }

  // what the robot reports (tiny repeatability noise)
  const Mat4 reported = makeT(rodrigues(Vec3(m.gauss(kDeg * 0.01), m.gauss(kDeg * 0.01), m.gauss(kDeg * 0.01))) * rotOf(flangeTrue),
                              transOf(flangeTrue) + Vec3(m.gauss(Impl::kRobotPosNoise), m.gauss(Impl::kRobotPosNoise), m.gauss(Impl::kRobotPosNoise)));

  // what the camera measures: detect the pattern, then estimate the plate pose with the CALIBRATED intrinsics
  auto detected = m.detect(camFromPlateTrue, m.KL, m.distL);
  const Mat3 Ke(m.cam.fxL, 0, m.cam.cxL, 0, m.cam.fyL, m.cam.cyL, 0, 0, 1);
  const Dist de(m.cam.distL[0], m.cam.distL[1], m.cam.distL[2], m.cam.distL[3], m.cam.distL[4]);
  cv::Mat rvec, tvec;
  try {
    if (!cv::solvePnP(m.plate, detected, Ke, de, rvec, tvec, false, cv::SOLVEPNP_IPPE)) throw cv::Exception();
    cv::solvePnPRefineLM(m.plate, detected, Ke, de, rvec, tvec);
  } catch (const cv::Exception&) {
    r.message = m.message = "Could not estimate the plate pose.";
    return r;
  }
  cv::Mat Rm;
  cv::Rodrigues(rvec, Rm);
  Mat4 camFromPlate = makeT(Mat3(Rm), Vec3(tvec));

  m.baseFromFlange.push_back(reported);
  m.cameraFromPlate.push_back(camFromPlate);

  const Vec3 t = transOf(reported);
  const Vec3 rpy = rodrigues(rotOf(reported));
  r.ok = true;
  r.count = handEyePoseCount();
  r.image = m.render(camFromPlateTrue, detected);
  if (!m.imageDir.empty()) {
    m.writeImage("hand_eye", "pose_" + Impl::num(r.count) + ".png", m.drawScene(camFromPlateTrue, m.KL, m.distL));
    m.writePoseCsv();
  }
  char buf[200];
  std::snprintf(buf, sizeof buf, "Robot pose %d: flange at x=%.3f y=%.3f z=%.3f m, rotation %.1f deg", r.count, t[0], t[1], t[2],
                cv::norm(rpy) / kDeg);
  r.message = m.message = buf;
  return r;
}

HandEyeCalibration CalibrationSession::calibrateHandEye() {
  auto& m = *impl_;
  if (!m.cam.valid) {
    m.message = "Calibrate the camera first (step 1).";
    return HandEyeCalibration{};
  }
  if (handEyePoseCount() < kMinHandEyePoses) {
    m.message = "Need at least " + std::to_string(kMinHandEyePoses) + " robot poses (have " + std::to_string(handEyePoseCount()) + ").";
    return HandEyeCalibration{};
  }
  try {
    std::vector<cv::Mat> Rg, tg, Rt, tt;
    for (size_t i = 0; i < m.baseFromFlange.size(); ++i) {
      Rg.emplace_back(cv::Mat(rotOf(m.baseFromFlange[i])).clone());
      tg.emplace_back(cv::Mat(transOf(m.baseFromFlange[i])).clone());
      Rt.emplace_back(cv::Mat(rotOf(m.cameraFromPlate[i])).clone());
      tt.emplace_back(cv::Mat(transOf(m.cameraFromPlate[i])).clone());
    }
    cv::Mat Rc, tc;
    cv::calibrateHandEye(Rg, tg, Rt, tt, Rc, tc, cv::CALIB_HAND_EYE_PARK);
    const Mat4 X = makeT(Mat3(Rc), Vec3(tc));

    // quality without ground truth: the plate must appear at the SAME place in the base frame for every pose
    std::vector<Vec3> plateInBase;
    Vec3 mean(0, 0, 0);
    for (size_t i = 0; i < m.baseFromFlange.size(); ++i) {
      plateInBase.push_back(transOf(m.baseFromFlange[i] * X * m.cameraFromPlate[i]));
      mean += plateInBase.back();
    }
    mean *= 1.0 / plateInBase.size();
    double ss = 0;
    for (const auto& p : plateInBase) ss += cv::norm(Vec3(p - mean)) * cv::norm(Vec3(p - mean));

    HandEyeCalibration h;
    h.valid = true;
    for (int r = 0; r < 4; ++r)
      for (int c = 0; c < 4; ++c) h.flangeFromCamera[r * 4 + c] = X(r, c);
    h.scatterMm = std::sqrt(ss / plateInBase.size()) * 1000.0;
    h.transErrMm = cv::norm(Vec3(transOf(X) - transOf(m.flangeFromCameraTrue))) * 1000.0;
    h.rotErrDeg = angleBetween(rotOf(X), rotOf(m.flangeFromCameraTrue));
    h.poses = handEyePoseCount();
    m.he = h;
    m.message = "Hand-eye calibrated from " + std::to_string(h.poses) + " poses";
    return h;
  } catch (const cv::Exception& e) {
    m.message = std::string("Hand-eye calibration failed: ") + e.what();
    return HandEyeCalibration{};
  }
}

// ---------- persistence ----------

std::string CalibrationSession::toJson() const {
  using nlohmann::json;
  const auto& c = impl_->cam;
  const auto& h = impl_->he;
  json j;
  j["version"] = 1;
  if (c.valid)
    j["camera"] = {{"left", {{"fx", c.fxL}, {"fy", c.fyL}, {"cx", c.cxL}, {"cy", c.cyL}, {"dist", c.distL}}},
                   {"right", {{"fx", c.fxR}, {"fy", c.fyR}, {"cx", c.cxR}, {"cy", c.cyR}, {"dist", c.distR}}},
                   {"rotRL", c.rotRL}, {"transRL", c.transRL}, {"baseline", c.baseline},
                   {"rmsLeft", c.rmsLeft}, {"rmsRight", c.rmsRight}, {"rmsStereo", c.rmsStereo}, {"views", c.views}};
  if (h.valid)
    j["handEye"] = {{"flangeFromCamera", h.flangeFromCamera}, {"scatterMm", h.scatterMm}, {"transErrMm", h.transErrMm},
                    {"rotErrDeg", h.rotErrDeg}, {"poses", h.poses}};
  return j.dump();
}

CalibrationLevel CalibrationSession::levelOf(const std::string& text) {
  if (text.empty()) return CalibrationLevel::None;
  try {
    const auto j = nlohmann::json::parse(text);
    if (!j.contains("camera")) return CalibrationLevel::None;   // a hand-eye result alone is meaningless
    return j.contains("handEye") ? CalibrationLevel::Full : CalibrationLevel::IntrinsicOnly;
  } catch (const std::exception&) {
    return CalibrationLevel::None;
  }
}

bool CalibrationSession::loadJson(const std::string& text) {
  using nlohmann::json;
  try {
    const json j = json::parse(text);
    CameraCalibration c;
    HandEyeCalibration h;
    if (j.contains("camera")) {
      const auto& k = j.at("camera");
      c.valid = true;
      const auto& l = k.at("left");
      const auto& r = k.at("right");
      c.fxL = l.at("fx"); c.fyL = l.at("fy"); c.cxL = l.at("cx"); c.cyL = l.at("cy"); c.distL = l.at("dist");
      c.fxR = r.at("fx"); c.fyR = r.at("fy"); c.cxR = r.at("cx"); c.cyR = r.at("cy"); c.distR = r.at("dist");
      c.rotRL = k.at("rotRL"); c.transRL = k.at("transRL"); c.baseline = k.at("baseline");
      c.rmsLeft = k.at("rmsLeft"); c.rmsRight = k.at("rmsRight"); c.rmsStereo = k.at("rmsStereo"); c.views = k.at("views");
    }
    if (j.contains("handEye")) {
      const auto& k = j.at("handEye");
      h.valid = c.valid;  // a hand-eye result only makes sense together with its camera calibration
      h.flangeFromCamera = k.at("flangeFromCamera");
      h.scatterMm = k.at("scatterMm"); h.transErrMm = k.at("transErrMm"); h.rotErrDeg = k.at("rotErrDeg"); h.poses = k.at("poses");
    }
    impl_->cam = c;
    impl_->he = h;
    impl_->objViews.clear(); impl_->imgLeft.clear(); impl_->imgRight.clear();
    impl_->baseFromFlange.clear(); impl_->cameraFromPlate.clear();
    return true;
  } catch (const std::exception&) {
    return false;
  }
}

}  // namespace wm
