// Writes a ready-made calibration image set (simulated) into a folder:
//   calibration_plate.png/.txt            printable plate
//   camera_views/view_NN_left|right.png   step 1 images (stereo pairs, 1280x1024)
//   hand_eye/pose_NN.png, robot_poses.csv step 2 images (left camera) and the flange pose of each
// Usage: generate_cal_images.out [output_dir] [camera_views=16] [robot_poses=12]
#include <cstdio>
#include <cstdlib>
#include <string>

#include "Calibration/CalibrationSession.h"

int main(int argc, char** argv) {
  const std::string dir = argc > 1 ? argv[1] : "cal_images";
  const int views = argc > 2 ? std::atoi(argv[2]) : 16;
  const int poses = argc > 3 ? std::atoi(argv[3]) : 12;

  if (!wm::CalibrationSession::writePlateImage(dir)) {
    std::fprintf(stderr, "Cannot write to '%s'\n", dir.c_str());
    return 1;
  }
  wm::CalibrationSession s;
  s.setImageDirectory(dir);
  for (int i = 0; i < views; ++i) s.captureCameraView();
  const auto cam = s.calibrateCamera();
  if (!cam.valid) {
    std::fprintf(stderr, "Camera calibration failed: %s\n", s.lastMessage().c_str());
    return 1;
  }
  for (int i = 0; i < poses; ++i) s.captureRobotPose();
  const auto he = s.calibrateHandEye();
  std::printf("Wrote %d camera views and %d robot poses to %s\n", s.cameraViewCount(), s.handEyePoseCount(), dir.c_str());
  std::printf("Check: camera reprojection %.3f px, hand-eye scatter %s mm\n", cam.rmsStereo,
              he.valid ? std::to_string(he.scatterMm).substr(0, 4).c_str() : "n/a");
  return 0;
}
