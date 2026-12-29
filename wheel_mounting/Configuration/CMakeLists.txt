# Configuration module: reads/writes the JSON files (Sensor.json, CommunicationInterface.json, App.json).
# Plain C++ records only - it knows nothing about the Sensor, Communication or GUI modules.
find_package(nlohmann_json REQUIRED)

add_library(Configuration STATIC src/ConfigStore.cpp)
add_library(wm::Configuration ALIAS Configuration)
target_include_directories(Configuration PUBLIC include)
target_link_libraries(Configuration PUBLIC nlohmann_json::nlohmann_json)

add_executable(config_tests tests/config_tests.cpp)
target_link_libraries(config_tests PRIVATE wm::Configuration GTest::gtest_main)
set_target_properties(config_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Configuration/config_tests.out
gtest_discover_tests(config_tests DISCOVERY_MODE PRE_TEST)
