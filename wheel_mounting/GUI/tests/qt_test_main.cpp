// main() of the tests that need Qt: Google Test plus one QApplication for all tests.
#include <gtest/gtest.h>

#include <QApplication>

int main(int argc, char** argv) {
  ::testing::InitGoogleTest(&argc, argv);
  if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) qputenv("QT_QPA_PLATFORM", "offscreen");   // no windows, no display needed
  QApplication app(argc, argv);
  return RUN_ALL_TESTS();
}
