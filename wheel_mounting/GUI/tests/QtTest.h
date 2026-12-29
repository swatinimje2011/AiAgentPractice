#pragma once
// Shared by the tests that need Qt (GUI, PlcSimulator); main() is in qt_test_main.cpp.
#include <gtest/gtest.h>

#include <QApplication>
#include <QColor>
#include <QDialog>
#include <QDialogButtonBox>
#include <QElapsedTimer>
#include <QMessageBox>
#include <QPushButton>
#include <QString>
#include <QTimer>
#include <functional>
#include <ostream>

// Readable values in the messages of failed tests.
inline void PrintTo(const QString& s, std::ostream* os) { *os << '"' << s.toStdString() << '"'; }
inline void PrintTo(const QColor& c, std::ostream* os) { *os << c.name().toStdString(); }

/// Runs the event loop until done() or the timeout; returns done().
inline bool waitFor(const std::function<bool()>& done, int ms = 6000) {
  QElapsedTimer t;
  t.start();
  while (!done()) {
    if (t.elapsed() > ms) return false;
    QApplication::processEvents(QEventLoop::AllEvents, 10);
  }
  return true;
}

/// Answers the modal dialog that opens next: a message box with the given button, an Add dialog with OK.
inline void acceptDialogLater(QMessageBox::StandardButton confirm = QMessageBox::Yes) {
  QTimer::singleShot(0, [confirm] {
    QWidget* w = QApplication::activeModalWidget();
    if (auto* box = qobject_cast<QMessageBox*>(w)) box->button(confirm)->click();
    else if (auto* d = qobject_cast<QDialog*>(w)) d->findChild<QDialogButtonBox*>()->button(QDialogButtonBox::Ok)->click();
  });
}

inline QPushButton* buttonWithText(QWidget* parent, const QString& text) {
  for (auto* b : parent->findChildren<QPushButton*>()) if (b->text() == text) return b;
  return nullptr;
}

/// Widgets removed with deleteLater() (e.g. old tiles) are gone afterwards.
inline void flushDeletes() { QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete); }
