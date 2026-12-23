#include "GUI/WorkflowWidget.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QPlainTextEdit>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "GUI/WorkflowRunner.h"

namespace wm {

namespace {
const char* const kStateNames[] = {"Reset", "Ready", "Prepare", "Scan", "Process", "Done"};
const char* const kPoseNames[] = {"X", "Y", "Z", "Yaw", "Pitch", "Roll"};

QString hex(const TelegramBytes& b) {
  QString s;
  for (std::size_t i = 0; i < b.size(); ++i) s += QString("%1 ").arg(b[i], 2, 16, QLatin1Char('0')).toUpper();
  return s.trimmed();
}
QLabel* monospace(const char* name) {
  auto* l = new QLabel;
  l->setObjectName(name);
  l->setStyleSheet("font-family: monospace; font-size: 12px;");
  l->setTextInteractionFlags(Qt::TextSelectableByMouse);
  l->setToolTip("Byte 1 ... 22, hexadecimal");
  return l;
}
}  // namespace

WorkflowWidget::WorkflowWidget(WorkflowRunner& runner, QWidget* parent) : QWidget(parent), runner_(runner) {
  // ---- PLC / robot -> app ----
  auto* plcBox = new QGroupBox("From PLC / robot (command)");
  const auto bitRowOf = [](std::array<QLabel*, 6>& bits, const char* prefix) {
    auto* row = new QHBoxLayout;
    for (int i = 0; i < 6; ++i) {
      bits[i] = new QLabel(kStateNames[i]);
      bits[i]->setObjectName(QString(prefix) + kStateNames[i]);
      bits[i]->setAlignment(Qt::AlignCenter);
      row->addWidget(bits[i]);
    }
    return row;
  };
  inIds_ = new QLabel;
  inIds_->setObjectName("inIds");
  auto* ids = new QFormLayout;
  ids->addRow("App / Sensor ID:", inIds_);

  auto* offsetBox = new QGroupBox("Simulated wheel position (relative to the ZeroMeasurement)");
  auto* offsets = new QGridLayout(offsetBox);
  for (int i = 0; i < 6; ++i) {
    auto* s = offset_[i] = new QDoubleSpinBox;
    s->setObjectName(QString("offset") + kPoseNames[i]);
    const double limit = i < 3 ? 100 : i == 3 ? 180 : 20;
    s->setRange(-limit, limit);
    s->setDecimals(1);
    s->setSuffix(i < 3 ? " mm" : QString::fromUtf8(" °"));
    connect(s, &QDoubleSpinBox::valueChanged, this, &WorkflowWidget::onOffsetEdited);
    offsets->addWidget(new QLabel(kPoseNames[i]), i % 3, i / 3 * 2);
    offsets->addWidget(s, i % 3, i / 3 * 2 + 1);
  }
  auto* left = new QVBoxLayout(plcBox);
  left->addLayout(bitRowOf(inBits_, "inBit"));
  left->addLayout(ids);
  left->addWidget(offsetBox);
  left->addStretch(1);

  // ---- app -> PLC / robot ----
  auto* appBox = new QGroupBox("To PLC / robot (answer of this application)");
  state_ = new QLabel;
  state_->setObjectName("workflowState");
  state_->setStyleSheet("font-weight: bold;");
  ids_ = new QLabel;
  error_ = new QLabel;
  error_->setObjectName("workflowError");
  error_->setWordWrap(true);
  error_->setStyleSheet("color: #c0392b;");
  auto* info = new QFormLayout;
  info->addRow("State:", state_);
  info->addRow("App / Sensor ID:", ids_);
  auto* result = new QGridLayout;
  for (int i = 0; i < 6; ++i) {
    pose_[i] = new QLabel;
    pose_[i]->setObjectName(QString("result") + kPoseNames[i]);
    result->addWidget(new QLabel(QString(kPoseNames[i]) + ":"), i % 3, i / 3 * 2);
    result->addWidget(pose_[i], i % 3, i / 3 * 2 + 1);
  }
  auto* resultBox = new QGroupBox("Result: 6D pose difference");
  resultBox->setLayout(result);
  auto* right = new QVBoxLayout(appBox);
  right->addLayout(bitRowOf(bits_, "bit"));
  right->addLayout(info);
  right->addWidget(error_);
  right->addWidget(resultBox);
  right->addStretch(1);

  inBytes_ = monospace("inBytes");
  outBytes_ = monospace("outBytes");
  auto* bytes = new QFormLayout;
  bytes->addRow("Received:", inBytes_);
  bytes->addRow("Sent:", outBytes_);
  log_ = new QPlainTextEdit;
  log_->setObjectName("workflowLog");
  log_->setReadOnly(true);

  auto* sides = new QHBoxLayout;
  sides->addWidget(plcBox, 1);
  sides->addWidget(appBox, 1);
  auto* lay = new QVBoxLayout(this);
  lay->addLayout(sides);
  lay->addLayout(bytes);
  lay->addWidget(log_, 1);

  connect(&runner_, &WorkflowRunner::updated, this, &WorkflowWidget::refresh);
}

void WorkflowWidget::setInterface(std::shared_ptr<ICommInterface> item) {
  item_ = std::move(item);
  if (!item_) return;
  const WheelOffset o = runner_.simulatedOffset(item_);
  const double values[] = {o.xMm, o.yMm, o.zMm, o.yawDeg, o.pitchDeg, o.rollDeg};
  for (int i = 0; i < 6; ++i) {
    QSignalBlocker block(offset_[i]);
    offset_[i]->setValue(values[i]);
  }
  refresh();
}

void WorkflowWidget::onOffsetEdited() {
  runner_.setSimulatedOffset(item_, {offset_[0]->value(), offset_[1]->value(), offset_[2]->value(), offset_[3]->value(),
                                     offset_[4]->value(), offset_[5]->value()});
}

void WorkflowWidget::refresh() {
  if (!item_) return;
  const bool on = item_->isConnected();
  const auto& c = runner_.controller(item_);
  const PlcTelegram in = decode(item_->input()), out = decode(item_->output());

  state_->setText(!on ? "Not connected: connect the interface on the Properties tab"
                      : phaseText(c.phase()) + (c.appName().empty() ? QString() : " - App '" + QString::fromStdString(c.appName()) + "'"));
  error_->setText(runner_.problem(item_));
  ids_->setText(QString("%1 / %2").arg(out.appId).arg(out.sensorId));
  inIds_->setText(QString("%1 / %2").arg(in.appId).arg(in.sensorId));
  const auto show = [](QLabel* l, bool set) {
    l->setStyleSheet(set ? "background: #27ae60; color: white; border-radius: 4px; padding: 4px;"
                         : "background: #d5d8dc; color: #566573; border-radius: 4px; padding: 4px;");
  };
  for (int i = 0; i < 6; ++i) {
    show(inBits_[i], in.state & (1 << i));
    show(bits_[i], out.state & (1 << i));
  }
  const bool valid = out.state & kDone;
  const double values[] = {out.pose.xMm, out.pose.yMm, out.pose.zMm, out.pose.yawDeg, out.pose.pitchDeg, out.pose.rollDeg};
  for (int i = 0; i < 6; ++i)
    pose_[i]->setText(!valid ? QString("-") : i < 3 ? QString("%1 mm").arg(values[i], 0, 'f', 1)
                                                    : QString::fromUtf8("%1 °").arg(values[i], 0, 'f', 2));
  inBytes_->setText(hex(item_->input()));
  outBytes_->setText(hex(item_->output()));
  const QString text = runner_.log(item_).join('\n');
  if (text != log_->toPlainText()) {
    log_->setPlainText(text);
    log_->moveCursor(QTextCursor::End);
  }
}

}  // namespace wm
