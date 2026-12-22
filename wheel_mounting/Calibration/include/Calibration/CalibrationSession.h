#pragma once
#include <array>
#include <memory>
#include <string>
#include <vector>

namespace wm {

/// How far a sensor is calibrated.
enum class CalibrationLevel {
  None,           ///< nothing stored
  IntrinsicOnly,  ///< camera (intrinsic + stereo) calibration done, hand-eye missing
  Full            ///< camera and hand-eye calibration done
};

/// Small image type so OpenCV does not leak into other modules.
struct RgbImage {
  int width = 0, height = 0;
  std::vector<unsigned char> data;  ///< width*height*3, RGB
  bool empty() const { return data.empty(); }
};

/// Result of step 1: camera (intrinsic + stereo) calibration.
struct CameraCalibration {
  bool valid = false;
  double fxL = 0, fyL = 0, cxL = 0, cyL = 0;   ///< left camera [px]
  double fxR = 0, fyR = 0, cxR = 0, cyR = 0;   ///< right camera [px]
  std::array<double, 5> distL{}, distR{};      ///< k1 k2 p1 p2 k3
  std::array<double, 9> rotRL{};               ///< right-from-left rotation (row-major)
  std::array<double, 3> transRL{};             ///< right-from-left translation [m]
  double baseline = 0;                         ///< stereo baseline [m]
  double rmsLeft = 0, rmsRight = 0, rmsStereo = 0;  ///< reprojection error [px]
  int views = 0;
};

/// Result of step 2: hand-eye calibration (camera mounted on the robot flange).
struct HandEyeCalibration {
  bool valid = false;
  std::array<double, 16> flangeFromCamera{};   ///< 4x4 row-major: pose of the camera in the flange frame [m]
  double scatterMm = 0;    ///< spread of the plate position (robot base frame) over all poses - lower is better
  double transErrMm = 0;   ///< error vs the simulated truth [mm]   (simulation only)
  double rotErrDeg = 0;    ///< error vs the simulated truth [deg]  (simulation only)
  int poses = 0;
};

struct CaptureResult {
  bool ok = false;
  std::string message;  ///< what happened / why it failed
  int count = 0;        ///< captures so far in this step
  RgbImage image;       ///< simulated left-camera view with the detected pattern drawn on it
};

/// One calibration run for one (simulated) IDS Ensenso camera on a simulated robot flange.
///   Step 1  captureCameraView() x N  ->  calibrateCamera()
///   Step 2  captureRobotPose()  x N  ->  calibrateHandEye()     (needs step 1)
/// Everything is simulated: a calibration plate (circle grid) is "seen" by the camera with pixel noise,
/// and a robot moves the flange to varied poses. The simulation knows the true values, so the result
/// can be checked.
class CalibrationSession {
 public:
  static constexpr int kMinCameraViews = 8;
  static constexpr int kMinHandEyePoses = 6;

  explicit CalibrationSession(unsigned seed = 1234);
  ~CalibrationSession();
  CalibrationSession(const CalibrationSession&) = delete;
  CalibrationSession& operator=(const CalibrationSession&) = delete;

  // ---- step 1: camera calibration ----
  CaptureResult captureCameraView();
  CameraCalibration calibrateCamera();  ///< valid=false (and the reason in lastMessage()) if it failed
  void resetCameraViews();
  int cameraViewCount() const;

  // ---- step 2: hand-eye calibration ----
  CaptureResult captureRobotPose();
  HandEyeCalibration calibrateHandEye();
  void resetHandEyePoses();
  int handEyePoseCount() const;

  /// When set, every capture is also written to disk (the images the calibration was computed from):
  ///   <dir>/camera_views/view_NN_left.png, view_NN_right.png   (step 1, full resolution, no overlay)
  ///   <dir>/hand_eye/pose_NN.png, robot_poses.csv              (step 2, left camera + flange poses)
  /// An empty string (default) turns saving off. The directory is created when needed.
  void setImageDirectory(const std::string& dir);

  /// Writes the printable calibration plate (circle grid) as PNG plus a text file with its dimensions.
  /// Returns false if the files cannot be written.
  static bool writePlateImage(const std::string& dir);

  /// Throws everything away - captured views and poses AND both results - to start a calibration from scratch.
  void resetAll();

  const CameraCalibration& camera() const;
  const HandEyeCalibration& handEye() const;
  std::string lastMessage() const;

  // ---- persistence of the results (captured views are not stored) ----
  std::string toJson() const;
  /// Calibration level of a stored result (the text from toJson()); None for empty/invalid text.
  static CalibrationLevel levelOf(const std::string& json);
  bool loadJson(const std::string& json);  ///< false if the text is not a valid result; session unchanged then

 private:
  struct Impl;
  std::unique_ptr<Impl> impl_;
};

}  // namespace wm
