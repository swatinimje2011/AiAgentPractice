#include <gtest/gtest.h>
#include <unistd.h>

#include <cmath>
#include <filesystem>

#include "Calibration/CalibrationSession.h"

using wm::CalibrationLevel;
using wm::CalibrationSession;

static void calibrateCamera(CalibrationSession& s, int views) {
  for (int i = 0; i < views; ++i) s.captureCameraView();
  ASSERT_TRUE(s.calibrateCamera().valid);
}
static void calibrateHandEye(CalibrationSession& s, int poses) {
  for (int i = 0; i < poses; ++i) EXPECT_TRUE(s.captureRobotPose().ok);
  ASSERT_TRUE(s.calibrateHandEye().valid);
}

TEST(CalibrationSession, OrderOfTheStepsIsEnforced) {
  CalibrationSession s;
  EXPECT_FALSE(s.calibrateCamera().valid);                          // no views yet
  EXPECT_FALSE(s.captureRobotPose().ok);                            // step 2 needs step 1
  EXPECT_NE(s.lastMessage().find("camera first"), std::string::npos);
  EXPECT_FALSE(s.calibrateHandEye().valid);
}

TEST(CalibrationSession, CameraCalibration) {
  CalibrationSession s;
  for (int i = 0; i < CalibrationSession::kMinCameraViews - 1; ++i) {
    auto c = s.captureCameraView();
    EXPECT_TRUE(c.ok);
    EXPECT_EQ(c.count, i + 1);
    EXPECT_EQ(c.image.width, 640);
    EXPECT_EQ(c.image.height, 512);
    EXPECT_EQ(c.image.data.size(), 640u * 512u * 3u);
  }
  EXPECT_FALSE(s.calibrateCamera().valid);                          // 7 views are not enough
  for (int i = 0; i < 13; ++i) s.captureCameraView();         // 20 views
  const auto cam = s.calibrateCamera();
  EXPECT_TRUE(cam.valid);
  EXPECT_EQ(cam.views, 20);
  // truth: 1240 px (within 1%)
  EXPECT_NEAR(cam.fxL, 1240, 12);
  EXPECT_NEAR(cam.fyL, 1240, 12);
  EXPECT_NEAR(cam.cxL, 640, 6);
  EXPECT_NEAR(cam.cyL, 512, 6);
  EXPECT_NEAR(cam.baseline, 0.100, 0.001);                              // truth: 100 mm
  EXPECT_LT(cam.rmsLeft, 0.5);
  EXPECT_LT(cam.rmsRight, 0.5);
  EXPECT_LT(cam.rmsStereo, 0.5);
}

TEST(CalibrationSession, HandEyeCalibration) {
  CalibrationSession s;
  ASSERT_NO_FATAL_FAILURE(calibrateCamera(s, 20));
  for (int i = 0; i < CalibrationSession::kMinHandEyePoses - 1; ++i) EXPECT_TRUE(s.captureRobotPose().ok);
  EXPECT_FALSE(s.calibrateHandEye().valid);                         // 5 poses are not enough
  for (int i = 0; i < 7; ++i) EXPECT_TRUE(s.captureRobotPose().ok); // 12 poses
  const auto he = s.calibrateHandEye();
  EXPECT_TRUE(he.valid);
  EXPECT_EQ(he.poses, 12);
  EXPECT_NEAR(he.flangeFromCamera[3], 0.045, 0.005);   // truth t = (0.045, -0.070, 0.110) m
  EXPECT_NEAR(he.flangeFromCamera[7], -0.070, 0.005);
  EXPECT_NEAR(he.flangeFromCamera[11], 0.110, 0.005);
  EXPECT_LT(he.transErrMm, 5.0);
  EXPECT_LT(he.rotErrDeg, 0.5);
  EXPECT_LT(he.scatterMm, 5.0);
}

TEST(CalibrationSession, ResultsSurviveSaveAndLoad) {
  CalibrationSession s;
  ASSERT_NO_FATAL_FAILURE(calibrateCamera(s, 20));
  ASSERT_NO_FATAL_FAILURE(calibrateHandEye(s, 12));
  const auto cam = s.camera();
  const auto he = s.handEye();
  const std::string json = s.toJson();
  CalibrationSession s2;
  EXPECT_TRUE(s2.loadJson(json));
  EXPECT_TRUE(s2.camera().valid);
  EXPECT_NEAR(s2.camera().fxL, cam.fxL, 1e-9);
  EXPECT_EQ(s2.camera().distL, cam.distL);
  EXPECT_TRUE(s2.handEye().valid);
  EXPECT_EQ(s2.handEye().flangeFromCamera, he.flangeFromCamera);
  EXPECT_EQ(s2.handEye().poses, 12);
  EXPECT_EQ(s2.cameraViewCount(), 0);                           // captured views are not stored
  EXPECT_TRUE(s2.captureRobotPose().ok);                            // a loaded camera calibration can be used right away
  EXPECT_EQ(CalibrationSession::levelOf(json), (s.handEye().valid ? CalibrationLevel::Full : CalibrationLevel::IntrinsicOnly));
  // bad text leaves the session unchanged
  EXPECT_FALSE(s2.loadJson("not json"));
  EXPECT_TRUE(s2.camera().valid);
  EXPECT_FALSE(s2.loadJson(R"({"camera":{"left":{}}})"));
}

TEST(CalibrationSession, LevelOfStoredText) {
  EXPECT_EQ(CalibrationSession::levelOf(""), CalibrationLevel::None);
  EXPECT_EQ(CalibrationSession::levelOf("not json"), CalibrationLevel::None);
  EXPECT_EQ(CalibrationSession::levelOf(R"({"version":1})"), CalibrationLevel::None);
  EXPECT_EQ(CalibrationSession::levelOf(R"({"handEye":{}})"), CalibrationLevel::None);   // hand-eye alone is meaningless
  EXPECT_EQ(CalibrationSession::levelOf(R"({"camera":{}})"), CalibrationLevel::IntrinsicOnly);
  EXPECT_EQ(CalibrationSession::levelOf(R"({"camera":{},"handEye":{}})"), CalibrationLevel::Full);
}

TEST(CalibrationSession, NewCameraCalibrationDiscardsHandEye) {
  CalibrationSession s;
  ASSERT_NO_FATAL_FAILURE(calibrateCamera(s, 10));
  ASSERT_NO_FATAL_FAILURE(calibrateHandEye(s, 6));
  s.captureCameraView();
  EXPECT_TRUE(s.calibrateCamera().valid);
  EXPECT_FALSE(s.handEye().valid);
  EXPECT_EQ(s.handEyePoseCount(), 0);
}

TEST(CalibrationSession, WritesImageFiles) {
  namespace fs = std::filesystem;
  const fs::path dir = fs::temp_directory_path() / ("wm_cal_imgs_" + std::to_string(::getpid()));
  EXPECT_TRUE(CalibrationSession::writePlateImage(dir.string()));
  EXPECT_TRUE(fs::exists(dir / "calibration_plate.png"));
  EXPECT_GT(fs::file_size(dir / "calibration_plate.png"), 1000);
  EXPECT_TRUE(fs::exists(dir / "calibration_plate.txt"));

  CalibrationSession w;
  w.setImageDirectory(dir.string());
  for (int i = 0; i < 9; ++i) w.captureCameraView();
  EXPECT_TRUE(fs::exists(dir / "camera_views" / "view_01_left.png"));
  EXPECT_TRUE(fs::exists(dir / "camera_views" / "view_01_right.png"));
  EXPECT_TRUE(fs::exists(dir / "camera_views" / "view_09_right.png"));
  EXPECT_FALSE(fs::exists(dir / "camera_views" / "view_10_left.png"));
  EXPECT_TRUE(w.calibrateCamera().valid);
  w.captureRobotPose();
  w.captureRobotPose();
  EXPECT_TRUE(fs::exists(dir / "hand_eye" / "pose_01.png"));
  EXPECT_TRUE(fs::exists(dir / "hand_eye" / "pose_02.png"));
  EXPECT_TRUE(fs::exists(dir / "hand_eye" / "robot_poses.csv"));
  fs::remove_all(dir);

  CalibrationSession quiet;   // without a directory nothing is written
  quiet.captureCameraView();
  EXPECT_FALSE(fs::exists(dir));
}

TEST(CalibrationSession, ResetAllStartsFromScratch) {
  CalibrationSession r;
  for (int i = 0; i < 10; ++i) r.captureCameraView();
  EXPECT_TRUE(r.calibrateCamera().valid);
  for (int i = 0; i < 6; ++i) r.captureRobotPose();
  EXPECT_TRUE(r.calibrateHandEye().valid);
  r.resetAll();
  EXPECT_FALSE(r.camera().valid);
  EXPECT_FALSE(r.handEye().valid);
  EXPECT_EQ(r.cameraViewCount(), 0);
  EXPECT_EQ(r.handEyePoseCount(), 0);
  EXPECT_FALSE(r.captureRobotPose().ok);                           // step 2 is locked again
  EXPECT_EQ(r.toJson().find("camera"), std::string::npos);      // nothing left to store
  for (int i = 0; i < 10; ++i) r.captureCameraView();
  EXPECT_TRUE(r.calibrateCamera().valid);                          // and it can be redone
}

TEST(CalibrationSession, ResetCameraViews) {
  CalibrationSession s;
  s.captureCameraView();
  s.resetCameraViews();
  EXPECT_EQ(s.cameraViewCount(), 0);
}

TEST(CalibrationSession, SameSeedGivesTheSameResult) {
  CalibrationSession a(7), b(7), c(8);
  for (int i = 0; i < 9; ++i) { a.captureCameraView(); b.captureCameraView(); c.captureCameraView(); }
  EXPECT_EQ(a.calibrateCamera().fxL, b.calibrateCamera().fxL);
  EXPECT_NE(a.camera().fxL, c.calibrateCamera().fxL);
}
