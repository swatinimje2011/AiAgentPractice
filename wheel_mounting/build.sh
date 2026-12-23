#!/usr/bin/env bash
# Usage: ./build.sh [modules|all] [--run]
#   modules (default): build the non-GUI modules (Sensor, Communication, Configuration, Calibration, Model, Application, Workflow) + their tests
#                        -> Sensor/*.out, Communication/*.out, Configuration/*.out, Calibration/*.out, Model/*.out Application/*.out Workflow/*.out
#   all              : also build GUI + app (needs Qt6)
#                        -> build/WheelMounting.out, build/PlcSimulator.out, build/TestExplorer.out, GUI/gui_tests.out, PlcSimulator/plc_simulator_tests.out
#   --run            : run the tests (modules) or start the application (all) after building
# (`sensor` is accepted as an alias of `modules`.)
set -euo pipefail
cd "$(dirname "$0")"

TARGET="modules"; RUN=0
for a in "$@"; do
  case "$a" in
    modules|sensor) TARGET="modules" ;;
    all) TARGET="all" ;;
    --run) RUN=1 ;;
    *) echo "Unknown argument: $a"; exit 2 ;;
  esac
done

missing=()
pkg-config --exists pcl_common 2>/dev/null || ls /usr/lib/*/cmake/pcl/PCLConfig.cmake >/dev/null 2>&1 || missing+=("libpcl-dev")
ls /usr/lib/*/cmake/opencv4/OpenCVConfig.cmake >/dev/null 2>&1 || missing+=("libopencv-dev")
[[ -f /usr/share/cmake/nlohmann_json/nlohmann_jsonConfig.cmake ]] || compgen -G "/usr/lib/*/cmake/nlohmann_json/nlohmann_jsonConfig.cmake" >/dev/null || missing+=("nlohmann-json3-dev")
ls /usr/lib/*/cmake/GTest/GTestConfig.cmake >/dev/null 2>&1 || missing+=("libgtest-dev")
if [[ "$TARGET" == "all" ]]; then
  ls /usr/lib/*/cmake/Qt6Widgets/Qt6WidgetsConfig.cmake >/dev/null 2>&1 || missing+=("qt6-base-dev")
fi
if (( ${#missing[@]} )); then
  echo "Missing build dependencies: ${missing[*]}"
  echo "Install with: sudo apt install ${missing[*]}"
  exit 1
fi

GUI=OFF; [[ "$TARGET" == "all" ]] && GUI=ON
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DBUILD_GUI=$GUI
cmake --build build -j"$(nproc)"

if [[ "$TARGET" == "all" ]]; then
  echo "Built: build/WheelMounting.out build/PlcSimulator.out build/TestExplorer.out"
  (( RUN )) && exec ./build/WheelMounting.out
else
  echo "Built: Sensor/*.out Communication/*.out Configuration/*.out Calibration/*.out Model/*.out Application/*.out Workflow/*.out"
  if (( RUN )); then
    rc=0
    for t in Sensor/sensor_tests.out Sensor/sensor_manager_tests.out Communication/comm_tests.out Configuration/config_tests.out Calibration/calibration_tests.out Model/model_tests.out Application/application_tests.out Workflow/workflow_tests.out; do
      echo "=== $t"; "./$t" || rc=1
    done
    exit $rc
  fi
fi
exit 0
