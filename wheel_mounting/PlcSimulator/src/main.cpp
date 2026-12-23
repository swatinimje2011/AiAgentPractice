#include <QApplication>

#include "PlcSimulator/SimulatorWindow.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  wm::SimulatorWindow w;
  w.show();
  return app.exec();
}
