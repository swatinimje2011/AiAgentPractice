#pragma once
#include <QElapsedTimer>
#include <QMap>
#include <QObject>
#include <QString>
#include <deque>

#include "Communication/PlcTelegram.h"

class QTcpServer;
class QTcpSocket;
class QTimer;

namespace wm {

/// Numbers of the running (or last) stress test.
struct StressStats {
  int planned = 0, passed = 0, failed = 0;
  qint64 minMs = 0, maxMs = 0, sumMs = 0;   ///< duration of the passed cycles, without any delays
  QMap<QString, int> failures;              ///< reason -> how often
  int finished() const { return passed + failed; }
  double averageMs() const { return passed ? static_cast<double>(sumMs) / passed : 0.0; }
};

/// The PLC: a TCP server for one Wheel Mounting application. Sends its telegram when it changes and every 100 ms.
/// Commands are sent by hand (command()) or by the automatic cycle (runCycle()).
class SimulatedPlc : public QObject {
  Q_OBJECT
 public:
  static constexpr int kSendMs = 100;
  static constexpr int kSilenceMs = 3000;        ///< no telegram for this long = connection lost
  static constexpr int kAnswerTimeoutMs = 5000;  ///< automatic cycle: longest wait for one answer

  explicit SimulatedPlc(QObject* parent = nullptr);
  ~SimulatedPlc() override;

  /// Empty = ok, otherwise why the port cannot be used. `allowOthers`: also accept other computers.
  QString start(quint16 port, bool allowOthers = false);
  void stop();
  bool isRunning() const;
  quint16 port() const;
  bool isConnected() const { return client_ != nullptr; }
  QString clientAddress() const;

  /// Sends one command. If the same bit is set already it is cleared first, so the command is executed again.
  void command(StateBit bit, quint16 appId, quint16 sensorId);
  /// Sets a single bit of the telegram (bytes counted from 1) and sends it. Only bytes 1 and 3-8 can be set.
  /// `oneStateOnly`: switching a state bit on switches the other state bits off in the same telegram.
  void setBit(int byteNo, int bit, bool on, bool oneStateOnly = true);
  /// The ID bytes. Like in a real PLC they are always in the telegram, not only with Prepare.
  void setIds(quint16 appId, quint16 sensorId);
  /// Reset, Ready, Prepare, Scan, Process, Done - each one after the answer to the one before.
  void runCycle(quint16 appId, quint16 sensorId);
  /// Pause inside every cycle (single or stress test): from an answer to the next command. Takes effect with the next cycle.
  void setCommandDelay(int ms) { if (!busy()) commandDelayMs_ = ms > 0 ? ms : 0; }
  int commandDelay() const { return commandDelayMs_; }
  /// Runs `cycles` complete cycles with `delayMs` between them. A failed cycle is counted and the test goes on;
  /// it ends early only when stopped or when the connection ends.
  void runStress(int cycles, int delayMs, quint16 appId, quint16 sensorId);
  void stopCycle();                             ///< stops a single cycle or the whole stress test
  bool cycleRunning() const { return !steps_.empty(); }
  bool stressRunning() const { return stress_; }
  bool busy() const { return cycleRunning() || stressRunning(); }   ///< no commands by hand meanwhile
  const StressStats& stressStats() const { return stats_; }

  TelegramBytes sent() const { return encode(out_); }
  TelegramBytes received() const { return in_; }

 signals:
  void changed();                               ///< connection, a telegram or the cycle changed
  void log(const QString& line);
  void cycleFinished(bool ok, const QString& text);   ///< also for every cycle of a stress test
  void stressFinished(bool complete);                 ///< false = ended early

 private:
  void onNewClient();
  void onData();
  void onTick();
  void dropClient(const QString& why);
  void nextStep();
  void checkStep();
  void startCycle();
  void endCycle(bool ok, const QString& text);
  void endStress(const QString& whyEarly);      ///< empty = all cycles done
  void logStep(const QString& line) { if (!stress_) emit log(line); }   ///< a stress test logs one line per cycle
  void send();

  QTcpServer* server_;
  QTcpSocket* client_ = nullptr;
  QTimer* tick_;
  PlcTelegram out_;
  TelegramBytes in_{};
  QByteArray buffer_;                           // received part of a telegram
  QElapsedTimer sinceSent_, sinceReceived_, sinceStep_;

  std::deque<StateBit> steps_;                  // front = waiting for the answer to this one
  quint16 cycleAppId_ = 0, cycleSensorId_ = 0;
  QElapsedTimer sinceCycle_;
  int commandDelayMs_ = 0;
  QTimer* stepPause_;                           // active = the front step is not sent yet
  QElapsedTimer sincePause_;
  qint64 pausedMs_ = 0;                         // sum of the pauses in this cycle

  bool stress_ = false;
  int delayMs_ = 0;
  QTimer* pause_;                               // delay between two cycles of a stress test
  StressStats stats_;
};

const char* stateName(StateBit bit);
QString errorText(std::uint16_t code);   ///< "301 AppIDNotFound"

}  // namespace wm
