# Application module: the "Apps" (a wheel-mounting setup = ZeroMeasurement model + sensor + interface).
# Plain C++, no GUI and no dependency on the other wm modules (it refers to them by name / id only).
add_library(Application STATIC src/ApplicationManager.cpp)
add_library(wm::Application ALIAS Application)
target_include_directories(Application PUBLIC include)

add_executable(application_tests tests/application_tests.cpp)
target_link_libraries(application_tests PRIVATE wm::Application GTest::gtest_main)
set_target_properties(application_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Application/application_tests.out
gtest_discover_tests(application_tests DISCOVERY_MODE PRE_TEST)
