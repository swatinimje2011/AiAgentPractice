cmake_minimum_required(VERSION 3.16)
project(wheel_mounting LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Tests: Google Test, one executable per module (sensor: two). Run all with: ctest --test-dir build
find_package(GTest REQUIRED)
include(GoogleTest)
enable_testing()

# Each module is a self-contained library: <Module>/{include,src,tests}.
option(BUILD_GUI "Build GUI module and application (needs Qt6)" ON)

add_subdirectory(Sensor)
add_subdirectory(Communication)
add_subdirectory(Configuration)
add_subdirectory(Calibration)
add_subdirectory(Model)
add_subdirectory(Application)
add_subdirectory(Workflow)
if(BUILD_GUI)
  add_subdirectory(GUI)
  add_subdirectory(PlcSimulator)   # second program: plays the PLC
  add_subdirectory(App)   # thin executable that wires the modules together
  add_subdirectory(TestExplorer)   # third program: lists and runs all tests; keep it last (it collects the test programs above)
endif()
