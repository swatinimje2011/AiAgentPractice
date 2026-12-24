#pragma once
#include <QObject>
#include <QProcess>
#include <QString>

namespace wm {

/// The PLC Simulator program, run as a child of this application: it never stays open longer than the application.
class PlcSimulatorProcess : public QObject {
  Q_OBJECT
 public:
  /// program: path of the executable; empty = PlcSimulator.out next to this application.
  explicit PlcSimulatorProcess(const QString& program = {}, QObject* parent = nullptr);
  ~PlcSimulatorProcess() override;   ///< closes the simulator

  void start();   ///< does nothing if it is running already
  void stop();    ///< closes it and waits until it has ended
  bool isRunning() const { return process_.state() != QProcess::NotRunning; }
  QString lastError() const { return error_; }   ///< why it could not be started; empty = no problem

 signals:
  void changed();   ///< started, ended (also when the user closed its window) or could not be started

 private:
  QString program_, error_;
  QProcess process_;
};

}  // namespace wm
