# Workflow module: runs an App on command of the PLC / robot (Reset, Ready, Prepare, Scan, Process, Done)
# and measures the 6D pose difference of the scanned wheel against the App's ZeroMeasurement.
# No GUI. This is the module that brings the others together.
find_package(OpenCV REQUIRED COMPONENTS core imgproc)

add_library(Workflow STATIC
  src/WheelPose.cpp
  src/WorkflowController.cpp
)
add_library(wm::Workflow ALIAS Workflow)
target_include_directories(Workflow PUBLIC include)
target_include_directories(Workflow PRIVATE ${OpenCV_INCLUDE_DIRS})   # OpenCV stays out of the public headers
target_link_libraries(Workflow PUBLIC wm::Sensor wm::Communication wm::Model wm::Application
                               PRIVATE wm::Calibration opencv_core opencv_imgproc)

add_executable(workflow_tests tests/workflow_tests.cpp)
target_link_libraries(workflow_tests PRIVATE wm::Workflow GTest::gtest_main)
set_target_properties(workflow_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Workflow/workflow_tests.out
gtest_discover_tests(workflow_tests DISCOVERY_MODE PRE_TEST)
