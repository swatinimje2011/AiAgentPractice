#include "GUI/WorkflowRunner.h"

#include <QTime>
#include <QTimer>
#include <algorithm>

namespace wm {

WorkflowRunner::WorkflowRunner(CommInterfaceManager& interfaces, ApplicationManager& apps, ModelManager& models,
                               SensorManager& sensors, QObject* parent)
    : QObject(parent), interfaces_(interfaces), apps_(apps), models_(models), sensors_(sensors) {
  timer_ = new QTimer(this);
  connect(timer_, &QTimer::timeout, this, &WorkflowRunner::poll);
  timer_->start(kCycleMs);
}

WorkflowRunner::Entry& WorkflowRunner::entry(const std::shared_ptr<ICommInterface>& item) {
  Entry& e = entries_[item];
  if (!e.controller) restart(e);
  return e;
}

void WorkflowRunner::restart(Entry& e) {
  const WheelOffset offset = e.controller ? e.controller->simulatedOffset() : WheelOffset{};
  e.controller = std::make_unique<WorkflowController>(apps_, models_, sensors_);
  e.controller->setSimulatedOffset(offset);
  e.controller->onRun = [this](const RunResult& r) {
    ++(r.ok() ? runsOk_ : runsFailed_);
    results_.push_back(r);
    emit runFinished();
  };
  e.controller->onLog = [&e](const std::string& text) {   // map entries keep their address
    e.log << QTime::currentTime().toString("HH:mm:ss") + "  " + QString::fromStdString(text);
    if (e.log.size() > 200) e.log.removeFirst();
  };
}

void WorkflowRunner::poll() {
  const auto items = interfaces_.interfaces();
  for (auto it = entries_.begin(); it != entries_.end();)   // deleted interfaces
    it = std::find(items.begin(), items.end(), it->first) == items.end() ? entries_.erase(it) : std::next(it);

  bool changed = false, lost = false;
  for (const auto& item : items) {
    Entry& e = entry(item);
    if (item->isConnected() != e.connected) {
      e.connected = item->isConnected();
      if (!e.connected && !item->linkError().empty()) {
        lost = e.lost = true;
        const auto code = static_cast<std::uint16_t>(ErrorCode::ConnectionLost);
        e.controller->onLog("Error " + std::to_string(code) + " " + errorName(code) + " - " + item->linkError() + ".");
      }
      restart(e);   // never continue an old job on a new connection
      if (e.connected && e.lost) {
        e.controller->reportConnectionLost();
        e.lost = false;
      }
      changed = true;
    }
    if (!e.connected) continue;
    const TelegramBytes received = item->nextInput();
    if (received != e.received) { e.received = received; changed = true; }
    const auto logged = e.log.isEmpty() ? QString() : e.log.last();
    const auto count = e.log.size();
    const TelegramBytes answer = encode(e.controller->step(decode(received), item->name()));
    if (answer != item->output() || e.log.size() != count || (count && e.log.last() != logged)) changed = true;
    item->setOutput(answer);
  }
  if (changed) emit updated();
  if (lost) emit connectionLost();
}

QString WorkflowRunner::problem(const std::shared_ptr<ICommInterface>& item) {
  // Not connected: nothing can be sent, but a broken connection is still an error to show.
  const bool on = item->isConnected();
  const std::string text = on ? controller(item).lastError() : item->linkError();
  if (text.empty()) return {};
  const std::uint16_t code = on ? decode(item->output()).error : static_cast<std::uint16_t>(ErrorCode::ConnectionLost);
  return (code ? QString("Error %1 %2\n").arg(code).arg(errorName(code)) : QString()) + QString::fromStdString(text);
}

void WorkflowRunner::setSimulatedOffset(const std::shared_ptr<ICommInterface>& item, const WheelOffset& o) {
  if (item) entry(item).controller->setSimulatedOffset(o);
}

WheelOffset WorkflowRunner::simulatedOffset(const std::shared_ptr<ICommInterface>& item) {
  return entry(item).controller->simulatedOffset();
}

}  // namespace wm
