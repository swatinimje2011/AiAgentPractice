# Sensor module: sensor interface, simulated sensors, synthetic wheel scene.
# No GUI / Qt dependency.
find_package(PCL REQUIRED COMPONENTS common)

add_library(Sensor STATIC
  src/SimWheelScene.cpp
  src/SensorFactory.cpp
  src/SensorManager.cpp
  src/SimEnsensoSensor.cpp
)
add_library(wm::Sensor ALIAS Sensor)
target_include_directories(Sensor PUBLIC include ${PCL_INCLUDE_DIRS})
target_link_libraries(Sensor PUBLIC ${PCL_LIBRARIES})
target_compile_definitions(Sensor PUBLIC ${PCL_DEFINITIONS})

add_executable(sensor_tests tests/sensors_test.cpp)
target_link_libraries(sensor_tests PRIVATE wm::Sensor GTest::gtest_main)
set_target_properties(sensor_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Sensor/sensor_tests.out
gtest_discover_tests(sensor_tests DISCOVERY_MODE PRE_TEST)

add_executable(sensor_manager_tests tests/sensor_manager_test.cpp)
target_link_libraries(sensor_manager_tests PRIVATE wm::Sensor GTest::gtest_main)
set_target_properties(sensor_manager_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
gtest_discover_tests(sensor_manager_tests DISCOVERY_MODE PRE_TEST)
