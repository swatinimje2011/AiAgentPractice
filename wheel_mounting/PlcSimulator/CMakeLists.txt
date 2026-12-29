# PLC Simulator: a separate program that plays the PLC for the Wheel Mounting application (TCP server).
# Shares only the telegram definition (Communication module) with it.
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)
set(CMAKE_AUTOMOC ON)

add_library(PlcSim STATIC
  include/PlcSimulator/SimulatedPlc.h
  include/PlcSimulator/SimulatorWindow.h
  include/PlcSimulator/BitsView.h
  src/SimulatedPlc.cpp
  src/SimulatorWindow.cpp
  src/BitsView.cpp
)
target_include_directories(PlcSim PUBLIC include)
target_link_libraries(PlcSim PUBLIC Qt6::Widgets Qt6::Network wm::Communication)

add_executable(plc_simulator src/main.cpp)
target_link_libraries(plc_simulator PRIVATE PlcSim)
set_target_properties(plc_simulator PROPERTIES
  OUTPUT_NAME PlcSimulator
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})   # wheel_mounting/build/PlcSimulator.out

# The tests run the simulator against the real application code.
add_executable(plc_simulator_tests tests/plc_simulator_tests.cpp ../GUI/tests/qt_test_main.cpp)
target_link_libraries(plc_simulator_tests PRIVATE PlcSim wm::GUI GTest::gtest)
# One test lets the application start and close the real simulator program.
add_dependencies(plc_simulator_tests plc_simulator)
target_compile_definitions(plc_simulator_tests PRIVATE PLC_SIMULATOR_PROGRAM="$<TARGET_FILE:plc_simulator>")
set_target_properties(plc_simulator_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
gtest_discover_tests(plc_simulator_tests DISCOVERY_MODE PRE_TEST)
