// Test Explorer: shows and runs the tests of all modules.
#include <QApplication>
#include <QDir>
#include <QThread>

#include "TestExplorer/ExplorerWindow.h"

int main(int argc, char** argv) {
  QApplication app(argc, argv);
  const QString buildDir = QCoreApplication::applicationDirPath();   // this program lies in the build folder
  const QStringList build{"cmake", "--build", buildDir, "-j", QString::number(qMax(1, QThread::idealThreadCount() - 2))};
  wm::ExplorerWindow w(wm::TestRunner::readProgramList(QDir(buildDir).filePath("test_programs.txt")), build);
  w.show();
  return app.exec();
}
