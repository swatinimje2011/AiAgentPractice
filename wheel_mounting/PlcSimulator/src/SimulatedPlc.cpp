#include "PlcSimulator/SimulatedPlc.h"

#include <QHostAddress>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <algorithm>

namespace wm {

const char* stateName(StateBit bit) {
  switch (bit) {
    case kReset: return "Reset";
    case kReady: return "Ready";
    case kPrepare: return "Prepare";
    case kScan: return "Scan";
    case kProcess: return "Process";
    case kDone: return "Done";
    default: return "-";
  }
}

namespace {
QString stateNames(std::uint8_t state) {
  QStringList names;
  for (int i = 0; i < 6; ++i)
    if (state & (1 << i)) names << stateName(static_cast<StateBit>(1 << i));
  return names.isEmpty() ? QString("no state") : names.join(" + ");
}
}  // namespace

QString errorText(std::uint16_t code) { return code ? QString("%1 %2").arg(code).arg(errorName(code)) : QString("0 (no error)"); }

SimulatedPlc::SimulatedPlc(QObject* parent) : QObject(parent) {
  server_ = new QTcpServer(this);
  tick_ = new QTimer(this);
  pause_ = new QTimer(this);
  pause_->setSingleShot(true);
  connect(pause_, &QTimer::timeout, this, &SimulatedPlc::startCycle);
  stepPause_ = new QTimer(this);
  stepPause_->setSingleShot(true);
  connect(stepPause_, &QTimer::timeout, this, [this] {
    pausedMs_ += sincePause_.elapsed();
    nextStep();
  });
  connect(server_, &QTcpServer::newConnection, this, &SimulatedPlc::onNewClient);
  connect(tick_, &QTimer::timeout, this, &SimulatedPlc::onTick);
}

SimulatedPlc::~SimulatedPlc() {
  if (client_) client_->disconnect(this);   // no signals while being destroyed
}

QString SimulatedPlc::start(quint16 port, bool allowOthers) {
  stop();
  if (!server_->listen(allowOthers ? QHostAddress::AnyIPv4 : QHostAddress::LocalHost, port))
    return QString("Port %1 cannot be used: %2").arg(port).arg(server_->errorString()) +
           (port > 0 && port < 1024 ? "\nPorts below 1024 need root rights on Linux. Use for example 2000 here and in the application."
                                    : "");
  tick_->start(20);
  emit log(QString("PLC started, waiting for the application on port %1.").arg(server_->serverPort()));
  emit changed();
  return {};
}

void SimulatedPlc::stop() {
  if (!isRunning()) return;
  server_->close();
  tick_->stop();
  if (client_) dropClient("PLC stopped");
  emit log("PLC stopped.");
  emit changed();
}

bool SimulatedPlc::isRunning() const { return server_->isListening(); }
quint16 SimulatedPlc::port() const { return server_->serverPort(); }
QString SimulatedPlc::clientAddress() const { return client_ ? client_->peerAddress().toString() : QString(); }

void SimulatedPlc::onNewClient() {
  while (QTcpSocket* s = server_->nextPendingConnection()) {
    if (client_) {   // one application at a time
      emit log("A second connection from " + s->peerAddress().toString() + " was refused.");
      s->abort();
      s->deleteLater();
      continue;
    }
    client_ = s;
    client_->setSocketOption(QAbstractSocket::LowDelayOption, 1);
    connect(client_, &QTcpSocket::readyRead, this, &SimulatedPlc::onData);
    connect(client_, &QTcpSocket::disconnected, this, [this] { dropClient("closed by the application"); });
    buffer_.clear();
    in_ = {};
    out_.state = kNoState;   // do not greet it with an old command
    sinceReceived_.start();
    emit log("Application connected from " + client_->peerAddress().toString() + ".");
    send();
    emit changed();
    if (client_ && client_->bytesAvailable()) onData();
  }
}

void SimulatedPlc::dropClient(const QString& why) {
  if (!client_) return;
  client_->disconnect(this);
  client_->abort();
  client_->deleteLater();
  client_ = nullptr;
  in_ = {};
  out_.state = kNoState;
  emit log("Connection ended: " + why + ".");
  if (cycleRunning()) endCycle(false, "the connection ended");
  if (stress_) endStress("the connection ended");
  emit changed();
}

void SimulatedPlc::send() {
  if (!client_) return;
  const TelegramBytes b = encode(out_);
  client_->write(reinterpret_cast<const char*>(b.data()), static_cast<qint64>(b.size()));
  sinceSent_.start();
}

void SimulatedPlc::onTick() {
  if (!client_) return;
  if (sinceReceived_.elapsed() > kSilenceMs) { dropClient("no data from the application"); return; }
  if (sinceSent_.elapsed() >= kSendMs) send();
  if (cycleRunning() && !stepPause_->isActive() && sinceStep_.elapsed() > kAnswerTimeoutMs)
    endCycle(false, QString("no answer to %1").arg(stateName(steps_.front())));
}

void SimulatedPlc::onData() {
  buffer_ += client_->readAll();
  while (client_ && buffer_.size() >= static_cast<int>(kTelegramSize)) {   // TCP is a stream: cut it into telegrams
    TelegramBytes b;
    std::copy_n(buffer_.constData(), kTelegramSize, reinterpret_cast<char*>(b.data()));
    buffer_.remove(0, kTelegramSize);
    sinceReceived_.start();
    if (b == in_) continue;
    const PlcTelegram before = decode(in_), now = decode(b);
    in_ = b;
    if (now.error != before.error && now.error) logStep("Application: error " + errorText(now.error));
    else if (now.state != before.state) logStep("Application: " + stateNames(now.state));
    checkStep();
    emit changed();
  }
}

void SimulatedPlc::command(StateBit bit, quint16 appId, quint16 sensorId) {
  if (!client_) return;
  if (out_.state == bit) {
    out_.state = kNoState;
    send();
  }
  out_.state = bit;
  out_.appId = appId;
  out_.sensorId = sensorId;
  send();
  logStep(QString("PLC: %1").arg(stateName(bit)) +
           (bit == kPrepare ? QString(" (App ID %1, Sensor ID %2)").arg(appId).arg(sensorId) : QString()));
  emit changed();
}

void SimulatedPlc::setBit(int byteNo, int bit, bool on, bool oneStateOnly) {
  if (!client_ || busy() || bit < 0 || bit > 7) return;
  if (!(byteNo == 1 && bit < 6) && !(byteNo >= 3 && byteNo <= 8)) return;
  TelegramBytes b = encode(out_);
  auto& byte = b[static_cast<std::size_t>(byteNo - 1)];
  const auto mask = static_cast<std::uint8_t>(1 << bit);
  if (on && byteNo == 1 && oneStateOnly) byte = 0;
  byte = static_cast<std::uint8_t>(on ? byte | mask : byte & ~mask);
  out_ = decode(b);
  send();
  emit log(QString("PLC: byte %1 bit %2").arg(byteNo).arg(bit) +
           (byteNo == 1 ? QString(" (%1)").arg(stateName(static_cast<StateBit>(mask))) : QString()) + (on ? " = 1" : " = 0"));
  emit changed();
}

void SimulatedPlc::setIds(quint16 appId, quint16 sensorId) {
  if (busy() || (out_.appId == appId && out_.sensorId == sensorId)) return;
  out_.appId = appId;
  out_.sensorId = sensorId;
  send();
  emit changed();
}

void SimulatedPlc::runCycle(quint16 appId, quint16 sensorId) {
  if (!client_ || busy()) return;
  cycleAppId_ = appId;
  cycleSensorId_ = sensorId;
  startCycle();
}

void SimulatedPlc::runStress(int cycles, int delayMs, quint16 appId, quint16 sensorId) {
  if (!client_ || busy() || cycles < 1) return;
  cycleAppId_ = appId;
  cycleSensorId_ = sensorId;
  delayMs_ = std::max(0, delayMs);
  stats_ = {};
  stats_.planned = cycles;
  stress_ = true;
  emit log(QString("Stress test: %1 cycles, %2 ms between cycles, %3 ms between commands (App ID %4, Sensor ID %5).")
               .arg(cycles).arg(delayMs_).arg(commandDelayMs_).arg(appId).arg(sensorId));
  startCycle();
}

void SimulatedPlc::startCycle() {
  sinceCycle_.start();
  pausedMs_ = 0;
  steps_ = {kReset, kReady, kPrepare, kScan, kProcess, kDone};
  nextStep();
}

void SimulatedPlc::stopCycle() {
  if (stress_) {
    stepPause_->stop();
    steps_.clear();   // an interrupted cycle is neither passed nor failed
    endStress("stopped by the user");
  } else if (cycleRunning()) {
    endCycle(false, "stopped by the user");
  }
}

void SimulatedPlc::nextStep() {
  sinceStep_.start();
  command(steps_.front(), cycleAppId_, cycleSensorId_);
  // The application may already show the answer: Reset after a Reset, and Done, which follows Process by itself.
  checkStep();
}

void SimulatedPlc::checkStep() {
  if (!cycleRunning() || stepPause_->isActive()) return;
  const StateBit step = steps_.front();
  const std::uint8_t answer = decode(in_).state;
  const StateBit wanted = step == kProcess ? kDone : step;   // Process is answered by Process, then Done
  if (answer == wanted) {
    if (step == kDone) {
      const PoseDiff p = decode(in_).pose;
      steps_.pop_front();
      endCycle(true, QString::fromUtf8("X %1  Y %2  Z %3 mm   Yaw %4  Pitch %5  Roll %6 °")
                         .arg(p.xMm, 0, 'f', 1).arg(p.yMm, 0, 'f', 1).arg(p.zMm, 0, 'f', 1)
                         .arg(p.yawDeg, 0, 'f', 2).arg(p.pitchDeg, 0, 'f', 2).arg(p.rollDeg, 0, 'f', 2));
      return;
    }
    steps_.pop_front();
    if (commandDelayMs_ > 0) {
      sincePause_.start();
      stepPause_->start(commandDelayMs_);
    } else {
      nextStep();
    }
  } else if (answer == kNoState && step != kReset) {   // before Reset it may still be an old refusal
    endCycle(false, QString("the application refused %1 with error %2").arg(stateName(step), errorText(decode(in_).error)));
  }
}

void SimulatedPlc::endCycle(bool ok, const QString& text) {
  stepPause_->stop();
  steps_.clear();
  if (!stress_) {
    emit log(ok ? "Cycle finished: " + text : "Cycle stopped: " + text + ".");
    emit cycleFinished(ok, text);
    emit changed();
    return;
  }

  const qint64 ms = sinceCycle_.elapsed() - pausedMs_;
  if (ok) {
    stats_.minMs = stats_.passed ? std::min(stats_.minMs, ms) : ms;
    stats_.maxMs = std::max(stats_.maxMs, ms);
    stats_.sumMs += ms;
    ++stats_.passed;
  } else {
    ++stats_.failed;
    ++stats_.failures[text];
  }
  emit log(QString("Cycle %1/%2 %3 (%4 ms): %5").arg(stats_.finished()).arg(stats_.planned).arg(ok ? "OK" : "FAILED").arg(ms).arg(text));
  emit cycleFinished(ok, text);
  if (stats_.finished() >= stats_.planned) endStress({});
  else if (client_) pause_->start(delayMs_);
  emit changed();
}

void SimulatedPlc::endStress(const QString& whyEarly) {
  pause_->stop();
  stress_ = false;
  emit log(QString("Stress test %1: %2 of %3 cycles run, %4 OK, %5 failed. Cycle time min %6 / average %7 / max %8 ms.")
               .arg(whyEarly.isEmpty() ? QString("finished") : "ended early (" + whyEarly + ")")
               .arg(stats_.finished()).arg(stats_.planned).arg(stats_.passed).arg(stats_.failed)
               .arg(stats_.minMs).arg(stats_.averageMs(), 0, 'f', 0).arg(stats_.maxMs));
  for (auto it = stats_.failures.cbegin(); it != stats_.failures.cend(); ++it) emit log(QString("   %1 x %2").arg(it.value()).arg(it.key()));
  emit stressFinished(whyEarly.isEmpty());
  emit changed();
}

}  // namespace wm
