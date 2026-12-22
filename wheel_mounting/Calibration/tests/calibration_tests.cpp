#include <cmath>
#include <filesystem>
#include <unistd.h>
#include <cstdio>

#include "Calibration/CalibrationSession.h"

static int failures = 0;
#define CHECK(c) do { if (!(c)) { std::printf("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main() {
  using wm::CalibrationSession;
  CalibrationSession s;

  // ---- order of the steps is enforced ----
  CHECK(!s.calibrateCamera().valid);                          // no views yet
  CHECK(!s.captureRobotPose().ok);                            // step 2 needs step 1
  CHECK(s.lastMessage().find("camera first") != std::string::npos);
  CHECK(!s.calibrateHandEye().valid);

  // ---- step 1: camera calibration ----
  for (int i = 0; i < CalibrationSession::kMinCameraViews - 1; ++i) {
    auto c = s.captureCameraView();
    CHECK(c.ok && c.count == i + 1 && c.image.width == 640 && c.image.height == 512 && c.image.data.size() == 640u * 512u * 3u);
  }
  CHECK(!s.calibrateCamera().valid);                          // 7 views are not enough
  for (int i = 0; i < 13; ++i) s.captureCameraView();         // 20 views
  const auto cam = s.calibrateCamera();
  CHECK(cam.valid && cam.views == 20);
  std::printf("camera: fxL=%.1f fyL=%.1f cxL=%.1f cyL=%.1f baseline=%.4f m rms L/R/S=%.3f/%.3f/%.3f px\n", cam.fxL, cam.fyL,
              cam.cxL, cam.cyL, cam.baseline, cam.rmsLeft, cam.rmsRight, cam.rmsStereo);
  CHECK(std::fabs(cam.fxL - 1240) < 12 && std::fabs(cam.fyL - 1240) < 12);   // truth: 1240 px (within 1%)
  CHECK(std::fabs(cam.cxL - 640) < 6 && std::fabs(cam.cyL - 512) < 6);
  CHECK(std::fabs(cam.baseline - 0.100) < 0.001);                              // truth: 100 mm
  CHECK(cam.rmsLeft < 0.5 && cam.rmsRight < 0.5 && cam.rmsStereo < 0.5);

  // ---- step 2: hand-eye calibration ----
  for (int i = 0; i < CalibrationSession::kMinHandEyePoses - 1; ++i) CHECK(s.captureRobotPose().ok);
  CHECK(!s.calibrateHandEye().valid);                         // 5 poses are not enough
  for (int i = 0; i < 7; ++i) CHECK(s.captureRobotPose().ok); // 12 poses
  const auto he = s.calibrateHandEye();
  CHECK(he.valid && he.poses == 12);
  std::printf("hand-eye: t=(%.4f %.4f %.4f) transErr=%.2f mm rotErr=%.3f deg scatter=%.2f mm\n", he.flangeFromCamera[3],
              he.flangeFromCamera[7], he.flangeFromCamera[11], he.transErrMm, he.rotErrDeg, he.scatterMm);
  CHECK(std::fabs(he.flangeFromCamera[3] - 0.045) < 0.005);   // truth t = (0.045, -0.070, 0.110) m
  CHECK(std::fabs(he.flangeFromCamera[7] + 0.070) < 0.005);
  CHECK(std::fabs(he.flangeFromCamera[11] - 0.110) < 0.005);
  CHECK(he.transErrMm < 5.0 && he.rotErrDeg < 0.5 && he.scatterMm < 5.0);

  // ---- results survive a save/load ----
  const std::string json = s.toJson();
  CalibrationSession s2;
  CHECK(s2.loadJson(json));
  CHECK(s2.camera().valid && std::fabs(s2.camera().fxL - cam.fxL) < 1e-9 && s2.camera().distL == cam.distL);
  CHECK(s2.handEye().valid && s2.handEye().flangeFromCamera == he.flangeFromCamera && s2.handEye().poses == 12);
  CHECK(s2.cameraViewCount() == 0);                           // captured views are not stored
  CHECK(s2.captureRobotPose().ok);                            // a loaded camera calibration can be used right away
  {
    using wm::CalibrationLevel;
    CHECK(CalibrationSession::levelOf(json) == (s.handEye().valid ? CalibrationLevel::Full : CalibrationLevel::IntrinsicOnly));
    CHECK(CalibrationSession::levelOf("") == CalibrationLevel::None);
    CHECK(CalibrationSession::levelOf("not json") == CalibrationLevel::None);
    CHECK(CalibrationSession::levelOf(R"({"version":1})") == CalibrationLevel::None);
    CHECK(CalibrationSession::levelOf(R"({"handEye":{}})") == CalibrationLevel::None);   // hand-eye alone is meaningless
    CHECK(CalibrationSession::levelOf(R"({"camera":{}})") == CalibrationLevel::IntrinsicOnly);
    CHECK(CalibrationSession::levelOf(R"({"camera":{},"handEye":{}})") == CalibrationLevel::Full);
  }
  CHECK(!s2.loadJson("not json") && s2.camera().valid);       // bad text leaves the session unchanged
  CHECK(!s2.loadJson(R"({"camera":{"left":{}}})"));

  // ---- new camera calibration invalidates the old hand-eye data ----
  s.captureCameraView();
  CHECK(s.calibrateCamera().valid);
  CHECK(!s.handEye().valid && s.handEyePoseCount() == 0);

  // ---- image files ----
  {
    namespace fs = std::filesystem;
    const fs::path dir = fs::temp_directory_path() / ("wm_cal_imgs_" + std::to_string(::getpid()));
    CHECK(CalibrationSession::writePlateImage(dir.string()));
    CHECK(fs::exists(dir / "calibration_plate.png") && fs::file_size(dir / "calibration_plate.png") > 1000);
    CHECK(fs::exists(dir / "calibration_plate.txt"));

    CalibrationSession w;
    w.setImageDirectory(dir.string());
    for (int i = 0; i < 9; ++i) w.captureCameraView();
    CHECK(fs::exists(dir / "camera_views" / "view_01_left.png") && fs::exists(dir / "camera_views" / "view_01_right.png"));
    CHECK(fs::exists(dir / "camera_views" / "view_09_right.png") && !fs::exists(dir / "camera_views" / "view_10_left.png"));
    CHECK(w.calibrateCamera().valid);
    w.captureRobotPose();
    w.captureRobotPose();
    CHECK(fs::exists(dir / "hand_eye" / "pose_01.png") && fs::exists(dir / "hand_eye" / "pose_02.png"));
    CHECK(fs::exists(dir / "hand_eye" / "robot_poses.csv"));
    fs::remove_all(dir);

    CalibrationSession quiet;   // without a directory nothing is written
    quiet.captureCameraView();
    CHECK(!fs::exists(dir));
  }

  // ---- resetAll: start from scratch ----
  {
    CalibrationSession r;
    for (int i = 0; i < 10; ++i) r.captureCameraView();
    CHECK(r.calibrateCamera().valid);
    for (int i = 0; i < 6; ++i) r.captureRobotPose();
    CHECK(r.calibrateHandEye().valid);
    r.resetAll();
    CHECK(!r.camera().valid && !r.handEye().valid && r.cameraViewCount() == 0 && r.handEyePoseCount() == 0);
    CHECK(!r.captureRobotPose().ok);                           // step 2 is locked again
    CHECK(r.toJson().find("camera") == std::string::npos);      // nothing left to store
    for (int i = 0; i < 10; ++i) r.captureCameraView();
    CHECK(r.calibrateCamera().valid);                          // and it can be redone
  }

  // ---- reset ----
  s.resetCameraViews();
  CHECK(s.cameraViewCount() == 0);

  // ---- repeatable with the same seed, different with another ----
  CalibrationSession a(7), b(7), c(8);
  for (int i = 0; i < 9; ++i) { a.captureCameraView(); b.captureCameraView(); c.captureCameraView(); }
  CHECK(a.calibrateCamera().fxL == b.calibrateCamera().fxL);
  CHECK(a.camera().fxL != c.calibrateCamera().fxL);

  std::printf("%s\n", failures ? "CALIBRATION TESTS FAILED" : "CALIBRATION TESTS PASSED");
  return failures ? 1 : 0;
}
