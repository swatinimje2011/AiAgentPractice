# Communication module: robot / PLC communication interfaces (KUKA, ABB, 64-bit PLC).
# No GUI and no third-party dependencies.
add_library(Communication STATIC
  src/CommInterfaceFactory.cpp
  src/CommInterfaceManager.cpp
  src/PlcTelegram.cpp
  src/ICommInterface.cpp
)
add_library(wm::Communication ALIAS Communication)
target_include_directories(Communication PUBLIC include)
find_package(Threads REQUIRED)
target_link_libraries(Communication PUBLIC Threads::Threads)

add_executable(comm_tests tests/comm_tests.cpp)
target_link_libraries(comm_tests PRIVATE wm::Communication GTest::gtest_main)
set_target_properties(comm_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})   # wheel_mounting/Communication/comm_tests.out
gtest_discover_tests(comm_tests DISCOVERY_MODE PRE_TEST)
