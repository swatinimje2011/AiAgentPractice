#include "PlcSimulator/SimulatorWindow.h"

#include <QCheckBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTabWidget>
#include <QTime>
#include <QVBoxLayout>
#include <algorithm>

#include "PlcSimulator/BitsView.h"

namespace wm {

namespace {
const char* const kPoseNames[] = {"X", "Y", "Z", "Yaw", "Pitch", "Roll"};
constexpr const char* kOn = "background: #27ae60; color: white; border-radius: 4px; padding: 4px;";
constexpr const char* kOff = "background: #d5d8dc; color: #566573; border-radius: 4px; padding: 4px;";

StateBit bitOf(int i) { return static_cast<StateBit>(1 << i); }
QString hex(const TelegramBytes& b) {
  QString s;
  for (auto v : b) s += QString("%1 ").arg(v, 2, 16, QLatin1Char('0')).toUpper();
  return s.trimmed();
}
QSpinBox* number(const char* name, int low, int value) {
  auto* s = new QSpinBox;
  s->setObjectName(name);
  s->setRange(low, 65535);
  s->setValue(value);
  s->setKeyboardTracking(false);   // a typed number counts when it is complete
  return s;
}
QLabel* label(const char* name, const char* style = "") {
  auto* l = new QLabel;
  l->setObjectName(name);
  l->setStyleSheet(style);
  return l;
}
}  // namespace

SimulatorWindow::SimulatorWindow(QWidget* parent) : QMainWindow(parent) {
  setWindowTitle("PLC Simulator");

  // ---- server ----
  port_ = number("port", 1, 2000);
  others_ = new QCheckBox("Allow other computers");
  others_->setToolTip("Off: only applications on this computer can connect");
  startBtn_ = new QPushButton;
  startBtn_->setObjectName("startButton");
  status_ = label("status");
  auto* server = new QGroupBox("PLC (TCP server)");
  auto* serverLay = new QHBoxLayout(server);
  serverLay->addWidget(new QLabel("Port:"));
  serverLay->addWidget(port_);
  serverLay->addWidget(others_);
  serverLay->addWidget(startBtn_);
  serverLay->addSpacing(12);
  serverLay->addWidget(status_, 1);

  // ---- PLC -> application ----
  commands_ = new QGroupBox("Commands to the application");
  commands_->setObjectName("commands");
  appId_ = number("appId", 0, 1);
  sensorId_ = number("sensorId", 0, 1);
  auto* ids = new QFormLayout;
  ids->addRow("App ID:", appId_);
  ids->addRow("Sensor ID:", sensorId_);
  auto* buttons = new QGridLayout;
  for (int i = 0; i < 6; ++i) {
    send_[i] = new QPushButton(stateName(bitOf(i)));
    send_[i]->setObjectName(QString("send") + stateName(bitOf(i)));
    send_[i]->setMinimumHeight(34);
    connect(send_[i], &QPushButton::clicked, this, [this, i] {
      plc_.command(bitOf(i), static_cast<quint16>(appId_->value()), static_cast<quint16>(sensorId_->value()));
    });
    buttons->addWidget(send_[i], i / 3, i % 3);
  }
  cycleBtn_ = new QPushButton;
  cycleBtn_->setObjectName("cycleButton");
  cycleBtn_->setMinimumHeight(38);
  cycleBtn_->setToolTip("Sends Reset, Ready, Prepare, Scan, Process and Done, each after the answer to the one before");
  cycle_ = label("cycleResult");
  cycle_->setWordWrap(true);
  auto* left = new QVBoxLayout(commands_);
  left->addLayout(ids);
  left->addLayout(buttons);
  commandDelay_ = number("commandDelay", 0, 500);
  commandDelay_->setMaximum(600000);
  commandDelay_->setSingleStep(100);
  commandDelay_->setSuffix(" ms");
  commandDelay_->setToolTip("Pause after each answer before the next command is sent.\nFor the complete cycle and the stress test");
  auto* delayForm = new QFormLayout;
  delayForm->addRow("Delay between commands:", commandDelay_);
  left->addLayout(delayForm);
  left->addWidget(cycleBtn_);
  left->addWidget(cycle_);

  stressCycles_ = number("stressCycles", 1, 100);
  stressCycles_->setMaximum(1000000);
  stressDelay_ = number("stressDelay", 0, 1000);
  stressDelay_->setMaximum(600000);
  stressDelay_->setSingleStep(100);
  stressDelay_->setSuffix(" ms");
  stressDelay_->setToolTip("Pause after each cycle before the next one starts");
  stressBtn_ = new QPushButton;
  stressBtn_->setObjectName("stressButton");
  stressBtn_->setMinimumHeight(38);
  stressBar_ = new QProgressBar;
  stressBar_->setObjectName("stressBar");
  stressBar_->setFormat("%v of %m cycles");
  stressText_ = label("stressResult");
  stressText_->setWordWrap(true);
  auto* stressBox = new QGroupBox("Stress test");
  auto* stressForm = new QFormLayout;
  stressForm->addRow("Number of cycles:", stressCycles_);
  stressForm->addRow("Delay between cycles:", stressDelay_);
  auto* stressLay = new QVBoxLayout(stressBox);
  stressLay->addLayout(stressForm);
  stressLay->addWidget(stressBtn_);
  stressLay->addWidget(stressBar_);
  stressLay->addWidget(stressText_);
  left->addWidget(stressBox);
  left->addStretch(1);

  // ---- application -> PLC ----
  auto* answer = new QGroupBox("Answer of the application");
  auto* bits = new QHBoxLayout;
  for (int i = 0; i < 6; ++i) {
    bits_[i] = label((std::string("bit") + stateName(bitOf(i))).c_str());
    bits_[i]->setText(stateName(bitOf(i)));
    bits_[i]->setAlignment(Qt::AlignCenter);
    bits->addWidget(bits_[i]);
  }
  ids_ = label("answerIds");
  error_ = label("answerError");
  auto* info = new QFormLayout;
  info->addRow("App / Sensor ID:", ids_);
  info->addRow("Error state:", error_);
  auto* result = new QGroupBox("Result: 6D pose difference");
  auto* grid = new QGridLayout(result);
  for (int i = 0; i < 6; ++i) {
    pose_[i] = label((std::string("result") + kPoseNames[i]).c_str(), "font-weight: bold;");
    grid->addWidget(new QLabel(QString(kPoseNames[i]) + ":"), i % 3, i / 3 * 2);
    grid->addWidget(pose_[i], i % 3, i / 3 * 2 + 1);
  }
  auto* right = new QVBoxLayout(answer);
  right->addLayout(bits);
  right->addLayout(info);
  right->addWidget(result);
  right->addStretch(1);

  const char* mono = "font-family: monospace; font-size: 12px;";
  sentBytes_ = label("sentBytes", mono);
  receivedBytes_ = label("receivedBytes", mono);
  for (auto* l : {sentBytes_, receivedBytes_}) {
    l->setToolTip("Byte 1 ... 22, hexadecimal");
    l->setTextInteractionFlags(Qt::TextSelectableByMouse);
  }
  auto* bytes = new QFormLayout;
  bytes->addRow("Sent:", sentBytes_);
  bytes->addRow("Received:", receivedBytes_);
  log_ = new QPlainTextEdit;
  log_->setObjectName("log");
  log_->setReadOnly(true);
  log_->setMaximumBlockCount(500);

  auto* commandPage = new QWidget;
  auto* sides = new QHBoxLayout(commandPage);
  sides->addWidget(commands_, 1);
  sides->addWidget(answer, 1);

  // ---- both telegrams bit by bit ----
  sentBits_ = new BitsView("out", true);
  receivedBits_ = new BitsView("in", false);
  oneState_ = new QCheckBox("Only one state bit at a time");
  oneState_->setObjectName("oneState");
  oneState_->setChecked(true);
  oneState_->setToolTip("On: switching a state on switches the previous one off, as the application expects.\n"
                        "Off: every bit is free, for example to test wrong telegrams");
  auto* sentBox = new QGroupBox("PLC sends (click a bit to toggle it)");
  auto* sentLay = new QVBoxLayout(sentBox);
  sentLay->addWidget(oneState_);
  sentLay->addWidget(sentBits_);
  auto* receivedBox = new QGroupBox("Application answers");
  auto* receivedLay = new QVBoxLayout(receivedBox);
  receivedLay->addSpacing(oneState_->sizeHint().height() + receivedLay->spacing());   // rows level with the left side
  receivedLay->addWidget(receivedBits_);
  auto* bitsPage = new QWidget;
  auto* bitsLay = new QHBoxLayout(bitsPage);
  bitsLay->addWidget(sentBox);
  bitsLay->addWidget(receivedBox);
  auto* scroll = new QScrollArea;
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);
  scroll->setWidget(bitsPage);
  auto* tabs = new QTabWidget;
  tabs->setObjectName("views");
  tabs->addTab(commandPage, "Commands");
  tabs->addTab(scroll, "Bits");
  auto* page = new QWidget;
  auto* lay = new QVBoxLayout(page);
  lay->addWidget(server);
  lay->addWidget(tabs, 4);
  lay->addLayout(bytes);
  lay->addWidget(log_, 1);
  setCentralWidget(page);
  resize(1290, 950);

  connect(sentBits_, &BitsView::bitToggled, this, [this](int byteNo, int bit, bool on) {
    plc_.setBit(byteNo, bit, on, oneState_->isChecked());
    refresh();
  });
  const auto idsEdited = [this] { plc_.setIds(static_cast<quint16>(appId_->value()), static_cast<quint16>(sensorId_->value())); };
  connect(appId_, &QSpinBox::valueChanged, this, idsEdited);
  connect(sensorId_, &QSpinBox::valueChanged, this, idsEdited);
  idsEdited();
  connect(startBtn_, &QPushButton::clicked, this, &SimulatorWindow::onStartStop);
  connect(cycleBtn_, &QPushButton::clicked, this, [this] {
    if (plc_.cycleRunning()) { plc_.stopCycle(); return; }
    cycle_->clear();
    plc_.setCommandDelay(commandDelay_->value());
    plc_.runCycle(static_cast<quint16>(appId_->value()), static_cast<quint16>(sensorId_->value()));
  });
  connect(stressBtn_, &QPushButton::clicked, this, [this] {
    if (plc_.stressRunning()) { plc_.stopCycle(); return; }
    cycle_->clear();
    plc_.setCommandDelay(commandDelay_->value());
    plc_.runStress(stressCycles_->value(), stressDelay_->value(), static_cast<quint16>(appId_->value()),
                   static_cast<quint16>(sensorId_->value()));
  });
  connect(&plc_, &SimulatedPlc::changed, this, &SimulatorWindow::refresh);
  connect(&plc_, &SimulatedPlc::log, this, [this](const QString& line) {
    log_->appendPlainText(QTime::currentTime().toString("HH:mm:ss.zzz") + "  " + line);
  });
  connect(&plc_, &SimulatedPlc::cycleFinished, this, [this](bool ok, const QString& text) {
    cycle_->setStyleSheet(ok ? "color: #1e8449;" : "color: #c0392b;");
    cycle_->setText(ok ? "Cycle OK: " + text : "Cycle stopped: " + text + ".");
  });
  refresh();
}

void SimulatorWindow::onStartStop() {
  if (plc_.isRunning()) { plc_.stop(); return; }
  const QString err = plc_.start(static_cast<quint16>(port_->value()), others_->isChecked());
  if (!err.isEmpty()) QMessageBox::warning(this, "PLC Simulator", err);
}

void SimulatorWindow::refresh() {
  const bool running = plc_.isRunning(), connected = plc_.isConnected(), stress = plc_.stressRunning(), cycling = plc_.busy();
  startBtn_->setText(running ? "Stop PLC" : "Start PLC");
  port_->setEnabled(!running);
  others_->setEnabled(!running);
  status_->setText(connected ? "<span style='color:#27ae60;'>&#9679; Application connected</span> (" + plc_.clientAddress() + ")"
                   : running ? "<span style='color:#d68910;'>&#9679; Waiting for the application</span>"
                             : "<span style='color:#dc3545;'>&#9679; Stopped</span>");
  commands_->setEnabled(connected);
  for (auto* b : send_) b->setEnabled(!cycling);
  appId_->setEnabled(!cycling);
  sensorId_->setEnabled(!cycling);
  cycleBtn_->setText(cycling && !stress ? "Stop cycle" : "Run complete cycle");
  cycleBtn_->setEnabled(!stress);
  stressBtn_->setText(stress ? "Stop stress test" : "Start stress test");
  stressBtn_->setEnabled(stress || !cycling);
  stressCycles_->setEnabled(!cycling);
  stressDelay_->setEnabled(!cycling);
  commandDelay_->setEnabled(!cycling);
  const StressStats& st = plc_.stressStats();
  stressBar_->setVisible(st.planned > 0);
  stressText_->setVisible(st.planned > 0);
  stressBar_->setRange(0, std::max(1, st.planned));
  stressBar_->setValue(st.finished());
  QString result = QString("OK: %1   Failed: %2").arg(st.passed).arg(st.failed);
  if (st.passed)
    result += QString("\nCycle time: min %1 / average %2 / max %3 ms").arg(st.minMs).arg(st.averageMs(), 0, 'f', 0).arg(st.maxMs);
  for (auto it = st.failures.cbegin(); it != st.failures.cend(); ++it) result += QString("\n%1 x %2").arg(it.value()).arg(it.key());
  stressText_->setText(result);
  stressText_->setStyleSheet(st.failed ? "color: #c0392b;" : st.passed ? "color: #1e8449;" : "");

  const PlcTelegram in = decode(plc_.received());
  for (int i = 0; i < 6; ++i) bits_[i]->setStyleSheet(in.state & bitOf(i) ? kOn : kOff);
  ids_->setText(QString("%1 / %2").arg(in.appId).arg(in.sensorId));
  error_->setText(errorText(in.error));
  error_->setStyleSheet(in.error ? "color: #c0392b; font-weight: bold;" : "");
  const double v[] = {in.pose.xMm, in.pose.yMm, in.pose.zMm, in.pose.yawDeg, in.pose.pitchDeg, in.pose.rollDeg};
  for (int i = 0; i < 6; ++i)
    pose_[i]->setText(!(in.state & kDone) ? QString("-") : i < 3 ? QString("%1 mm").arg(v[i], 0, 'f', 1)
                                                                 : QString::fromUtf8("%1 °").arg(v[i], 0, 'f', 2));
  const PlcTelegram out = decode(plc_.sent());
  {   // the IDs may have been changed bit by bit
    QSignalBlocker a(appId_), s(sensorId_);
    appId_->setValue(out.appId);
    sensorId_->setValue(out.sensorId);
  }
  sentBits_->setBytes(plc_.sent());
  sentBits_->setEnabled(connected && !cycling);
  receivedBits_->setBytes(plc_.received());
  sentBytes_->setText(hex(plc_.sent()));
  receivedBytes_->setText(hex(plc_.received()));
}

}  // namespace wm
