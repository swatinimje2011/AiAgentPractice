#include <QApplication>
#include <QDir>

#include "GUI/MainWindow.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);

  // Configuration lives next to the executable: build/Config (created on the first change).
  // WM_CONFIG_DIR overrides it, e.g. for experiments.
  QString configDir = qEnvironmentVariable("WM_CONFIG_DIR");
  if (configDir.isEmpty()) configDir = QCoreApplication::applicationDirPath() + "/Config";

  wm::MainWindow w(QDir::cleanPath(configDir));
  w.show();
  return app.exec();
}
