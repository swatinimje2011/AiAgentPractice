#pragma once
#include <QObject>
#include <QStringList>
#include <map>
#include <memory>
#include <vector>

#include "Communication/CommInterfaceManager.h"
#include "Workflow/WorkflowController.h"

class QTimer;

namespace wm {

/// Serves every connected communication interface: reads its input telegram, lets a WorkflowController
/// (one per interface) react, and writes the answer to its output. Runs on whatever page the GUI shows.
/// Scanning and processing are short with the simulated sensor and happen on the GUI thread.
class WorkflowRunner : public QObject {
  Q_OBJECT
 public:
  static constexpr int kCycleMs = 50;

  WorkflowRunner(CommInterfaceManager& interfaces, ApplicationManager& apps, ModelManager& models, SensorManager& sensors,
                 QObject* parent = nullptr);

  /// Simulation only: where the wheel is during this interface's scans.
  void setSimulatedOffset(const std::shared_ptr<ICommInterface>& item, const WheelOffset& o);
  WheelOffset simulatedOffset(const std::shared_ptr<ICommInterface>& item);

  const WorkflowController& controller(const std::shared_ptr<ICommInterface>& item) { return *entry(item).controller; }
  /// Runs of all interfaces since the application was started (not saved).
  int runsOk() const { return runsOk_; }
  int runsFailed() const { return runsFailed_; }
  const std::vector<RunResult>& results() const { return results_; }   ///< oldest first; run number = index + 1
  /// What is wrong with this interface, e.g. "Error 301 AppIDNotFound" and the details; empty = nothing.
  QString problem(const std::shared_ptr<ICommInterface>& item);
  QStringList log(const std::shared_ptr<ICommInterface>& item) { return entry(item).log; }

 public slots:
  void poll();   ///< one cycle; also called by the timer

 signals:
  void connectionLost();   ///< an interface was disconnected by its partner or the network
  void runFinished();   ///< results() got one more entry
  void updated();   ///< a telegram, a state or the log of some interface changed

 private:
  struct Entry {
    std::unique_ptr<WorkflowController> controller;
    QStringList log;
    bool connected = false;
    bool lost = false;          // the last connection broke; the PLC is told after reconnecting
    TelegramBytes received{};   // last telegram handled
  };
  Entry& entry(const std::shared_ptr<ICommInterface>& item);
  void restart(Entry& e);   ///< fresh controller; keeps the log and the simulated offset

  CommInterfaceManager& interfaces_;
  ApplicationManager& apps_;
  ModelManager& models_;
  SensorManager& sensors_;
  std::map<std::shared_ptr<ICommInterface>, Entry> entries_;
  QTimer* timer_;
  int runsOk_ = 0, runsFailed_ = 0;
  std::vector<RunResult> results_;
};

}  // namespace wm
