# Test Explorer: a separate program that lists and runs the Google Tests of all modules. Needs only Qt.
find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

add_library(TestExplorer STATIC
  include/TestExplorer/TestRunner.h
  include/TestExplorer/ExplorerWindow.h
  src/TestRunner.cpp
  src/ExplorerWindow.cpp
)
target_include_directories(TestExplorer PUBLIC include)
target_link_libraries(TestExplorer PUBLIC Qt6::Widgets)

add_executable(test_explorer src/main.cpp)
target_link_libraries(test_explorer PRIVATE TestExplorer)
set_target_properties(test_explorer PROPERTIES
  OUTPUT_NAME TestExplorer
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR})   # wheel_mounting/build/TestExplorer.out

add_executable(test_explorer_sample tests/sample.cpp)   # run by the tests below, not a test of the project
target_link_libraries(test_explorer_sample PRIVATE GTest::gtest_main)

add_executable(test_explorer_tests tests/test_explorer_tests.cpp ../GUI/tests/qt_test_main.cpp)
target_link_libraries(test_explorer_tests PRIVATE TestExplorer GTest::gtest)
target_compile_definitions(test_explorer_tests PRIVATE SAMPLE_PROGRAM="$<TARGET_FILE:test_explorer_sample>")
add_dependencies(test_explorer_tests test_explorer_sample)
set_target_properties(test_explorer_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
gtest_discover_tests(test_explorer_tests DISCOVERY_MODE PRE_TEST)

# build/test_programs.txt: "module|program" for every target named *_tests, so new modules appear by themselves.
get_property(module_dirs DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY SUBDIRECTORIES)
set(programs "")
foreach(dir IN LISTS module_dirs)
  get_filename_component(module ${dir} NAME)
  get_property(targets DIRECTORY ${dir} PROPERTY BUILDSYSTEM_TARGETS)
  foreach(t IN LISTS targets)
    if(t MATCHES "_tests$")
      string(APPEND programs "${module}|$<TARGET_FILE:${t}>\n")
    endif()
  endforeach()
endforeach()
file(GENERATE OUTPUT ${CMAKE_BINARY_DIR}/test_programs.txt CONTENT "${programs}")
