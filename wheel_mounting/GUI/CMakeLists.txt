# GUI module: Qt widgets. Depends only on the public headers of the other modules.
find_package(Qt6 REQUIRED COMPONENTS Widgets)
set(CMAKE_AUTOMOC ON)

# Headers are listed so AUTOMOC (moc) processes them; they live in include/, not next to the .cpp files.
add_library(GUI STATIC
  include/GUI/MainWindow.h
  include/GUI/SensorPanel.h
  include/GUI/CloudView.h
  include/GUI/AcquisitionWorker.h
  include/GUI/SensorTab.h
  include/GUI/AddItemDialog.h
  include/GUI/AddSensorDialog.h
  include/GUI/ConfigBinding.h
  include/GUI/CommunicationTab.h
  include/GUI/CommunicationDetailPage.h
  include/GUI/InterfaceImages.h
  include/GUI/SensorDetailPage.h
  include/GUI/LiveViewTab.h
  include/GUI/ItemTile.h
  include/GUI/CaptureWidget.h
  include/GUI/CalibrationWidget.h
  include/GUI/SensorImages.h
  include/GUI/ModelImages.h
  include/GUI/WheelDataForm.h
  include/GUI/AddModelDialog.h
  include/GUI/ModelDetailPage.h
  include/GUI/ModelTab.h
  include/GUI/AddAppDialog.h
  include/GUI/AppDetailPage.h
  include/GUI/AppTab.h
  include/GUI/ResultTab.h
  include/GUI/SettingsTab.h
  include/GUI/SlideSwitch.h
  include/GUI/Theme.h
  include/GUI/PlcSimulatorProcess.h
  include/GUI/WorkflowRunner.h
  include/GUI/WorkflowWidget.h
  src/MainWindow.cpp
  src/SensorPanel.cpp
  src/CloudView.cpp
  src/AcquisitionWorker.cpp
  src/SensorTab.cpp
  src/AddItemDialog.cpp
  src/AddSensorDialog.cpp
  src/ConfigBinding.cpp
  src/CommunicationTab.cpp
  src/CommunicationDetailPage.cpp
  src/InterfaceImages.cpp
  src/SensorDetailPage.cpp
  src/LiveViewTab.cpp
  src/ItemTile.cpp
  src/CaptureWidget.cpp
  src/CalibrationWidget.cpp
  src/SensorImages.cpp
  src/ModelImages.cpp
  src/WheelDataForm.cpp
  src/AddModelDialog.cpp
  src/ModelDetailPage.cpp
  src/ModelTab.cpp
  src/AddAppDialog.cpp
  src/AppDetailPage.cpp
  src/AppTab.cpp
  src/ResultTab.cpp
  src/SettingsTab.cpp
  src/SlideSwitch.cpp
  src/Theme.cpp
  src/PlcSimulatorProcess.cpp
  src/WorkflowRunner.cpp
  src/WorkflowWidget.cpp
)
add_library(wm::GUI ALIAS GUI)

# Optional real sensor photos: any resources/sensors/<typeId>.png is compiled in automatically.
file(GLOB SENSOR_PHOTOS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/sensors/*.png)
if(SENSOR_PHOTOS)
  qt_add_resources(GUI sensor_photos PREFIX "/sensors"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/sensors FILES ${SENSOR_PHOTOS})
endif()

file(GLOB INTERFACE_PHOTOS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/resources/interfaces/*.png)
if(INTERFACE_PHOTOS)
  qt_add_resources(GUI interface_photos PREFIX "/interfaces"
    BASE ${CMAKE_CURRENT_SOURCE_DIR}/resources/interfaces FILES ${INTERFACE_PHOTOS})
endif()
target_include_directories(GUI PUBLIC include)
target_link_libraries(GUI PUBLIC Qt6::Widgets wm::Sensor wm::Communication wm::Configuration wm::Calibration wm::Model wm::Application wm::Workflow)

add_executable(gui_tests tests/gui_tests.cpp tests/model_app_tests.cpp tests/workflow_gui_tests.cpp tests/qt_test_main.cpp)
target_link_libraries(gui_tests PRIVATE wm::GUI GTest::gtest)
set_target_properties(gui_tests PROPERTIES
  SUFFIX ".out"
  RUNTIME_OUTPUT_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
# One maths thread per test: ctest already runs the tests side by side (faster, and no overload).
gtest_discover_tests(gui_tests DISCOVERY_MODE PRE_TEST PROPERTIES ENVIRONMENT OMP_NUM_THREADS=1)
