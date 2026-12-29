#include "GUI/PlcSimulatorProcess.h"

#include <QCoreApplication>
#include <QDir>

#ifdef Q_OS_LINUX
#include <csignal>
#include <sys/prctl.h>
#endif

namespace wm {

namespace {
constexpr int kStopMs = 2000;   // then it is ended by force
}

PlcSimulatorProcess::PlcSimulatorProcess(const QString& program, QObject* parent)
    : QObject(parent),
      program_(program.isEmpty() ? QCoreApplication::applicationDirPath() + "/PlcSimulator.out" : program) {
  process_.setProcessChannelMode(QProcess::ForwardedChannels);   // its messages appear in the same terminal
#ifdef Q_OS_LINUX
  // Also closes the simulator when this application crashes or is killed, where the destructor does not run.
  process_.setChildProcessModifier([] { ::prctl(PR_SET_PDEATHSIG, SIGTERM); });
#endif
  connect(&process_, &QProcess::stateChanged, this, &PlcSimulatorProcess::changed);
  connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
    if (e != QProcess::FailedToStart) return;
    error_ = "Cannot start '" + QDir::toNativeSeparators(program_) + "': " + process_.errorString();
    emit changed();
  });
}

PlcSimulatorProcess::~PlcSimulatorProcess() {
  process_.disconnect(this);   // whoever listens may be half destroyed already
  stop();
}

void PlcSimulatorProcess::start() {
  if (isRunning()) return;
  error_.clear();
  process_.start(program_, QStringList());
}

void PlcSimulatorProcess::stop() {
  error_.clear();
  if (!isRunning()) return;
  process_.terminate();
  if (process_.waitForFinished(kStopMs)) return;
  process_.kill();
  process_.waitForFinished(kStopMs);
}

}  // namespace wm
