# Calibration module: simulated stereo camera (Ensenso-like), calibration plate, simulated robot,
# camera (intrinsic + stereo) calibration and hand-eye calibration (camera on the robot flange).
# Pure C++ + OpenCV; knows nothing about the other modules or the GUI.
find_package(OpenCV REQUIRED COMPONENTS core imgproc imgcodecs calib3d)
find_package(nlohmann_json REQUIRED)

add_library(Calibration STATIC src/CalibrationSession.cpp)
add_library(wm::Calibration ALIAS Calibration)
target_include_directories(Calibration PUBLIC include)
target_include_directories(Calibration PRIVATE ${OpenCV_INCLUDE_DIRS})   # OpenCV stays out of the public headers
target_link_libraries(Calibration PUBLIC nlohmann_json::nlohmann_json PRIVATE ${OpenCV_LIBS})

# Tool: writes a ready-made image set (plate + camera views + robot-pose images) to Calibration/cal_images
add_executable(generate_cal_images tools/generate_cal_images.cpp)
target_link_libraries(generate_cal_images PRIVATE wm::Calibration)
set_target_properties(generate_cal_images PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Calibration/generate_cal_images.out

add_executable(calibration_tests tests/calibration_tests.cpp)
target_link_libraries(calibration_tests PRIVATE wm::Calibration GTest::gtest_main)
set_target_properties(calibration_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Calibration/calibration_tests.out
# One maths thread per test: ctest already runs the tests side by side (faster, and no overload).
gtest_discover_tests(calibration_tests DISCOVERY_MODE PRE_TEST PROPERTIES ENVIRONMENT OMP_NUM_THREADS=1)
