add_executable(wheel_mounting src/main.cpp)
target_link_libraries(wheel_mounting PRIVATE wm::GUI wm::Sensor wm::Communication wm::Configuration wm::Model wm::Application)
set_target_properties(wheel_mounting PROPERTIES
  OUTPUT_NAME WheelMounting
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})   # wheel_mounting/build/WheelMounting.out
