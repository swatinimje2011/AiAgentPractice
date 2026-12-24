#include <QApplication>
#include <QDir>

#include "GUI/MainWindow.h"
#include "GUI/Theme.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  wm::applyTheme(app);

  // Configuration lives next to the executable: build/Config (created on the first change).
  // WM_CONFIG_DIR overrides it, e.g. for experiments.
  QString configDir = qEnvironmentVariable("WM_CONFIG_DIR");
  if (configDir.isEmpty()) configDir = QCoreApplication::applicationDirPath() + "/Config";

  wm::MainWindow w(QDir::cleanPath(configDir));
  w.show();
  return app.exec();
}
