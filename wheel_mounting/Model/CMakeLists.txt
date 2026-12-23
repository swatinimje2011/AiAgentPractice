# Model module: wheel models (Wheel Data + captured 3D point cloud, stored as PCD files).
# No GUI, and no dependency on the other wm modules.
find_package(PCL REQUIRED COMPONENTS common)

add_library(Model STATIC
  src/WheelData.cpp
  src/ModelManager.cpp
)
add_library(wm::Model ALIAS Model)
target_include_directories(Model PUBLIC include ${PCL_INCLUDE_DIRS})
target_link_libraries(Model PUBLIC ${PCL_LIBRARIES})
target_compile_definitions(Model PUBLIC ${PCL_DEFINITIONS})

add_executable(model_tests tests/model_tests.cpp)
target_link_libraries(model_tests PRIVATE wm::Model GTest::gtest_main)
set_target_properties(model_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Model/model_tests.out
gtest_discover_tests(model_tests DISCOVERY_MODE PRE_TEST)
