#include "PlcSimulator/BitsView.h"

#include <QGridLayout>
#include <QLabel>
#include <QToolButton>

#include "PlcSimulator/SimulatedPlc.h"   // stateName

namespace wm {

namespace {
const char* const kByteNames[kTelegramSize] = {
    "State", "unused", "Error state (high)", "Error state (low)", "App ID (high)", "App ID (low)", "Sensor ID (high)",
    "Sensor ID (low)", "unused", "unused", "X (high)", "X (low)", "Y (high)", "Y (low)", "Z (high)", "Z (low)",
    "Yaw (high)", "Yaw (low)", "Pitch (high)", "Pitch (low)", "Roll (high)", "Roll (low)"};

bool plcSets(int byteNo, int bit) { return byteNo == 1 ? bit < 6 : byteNo >= 3 && byteNo <= 8; }
}  // namespace

BitsView::BitsView(const QString& prefix, bool editable, QWidget* parent) : QWidget(parent) {
  setStyleSheet(
      "QToolButton { background: #d5d8dc; color: #34495e; border: 1px solid #aeb6bf; border-radius: 3px; font-size: 10px; }"
      "QToolButton:checked { background: #27ae60; color: white; }"
      "QToolButton[readOnlyBit=\"true\"] { border: none; }"
      "QToolButton:disabled:!checked { color: #99a3a4; }");
  auto* grid = new QGridLayout(this);
  grid->setHorizontalSpacing(3);
  grid->setVerticalSpacing(2);
  grid->addWidget(new QLabel("Byte"), 0, 0);
  for (int bit = 0; bit < 8; ++bit) grid->addWidget(new QLabel(QString("Bit %1").arg(bit)), 0, 9 - bit, Qt::AlignCenter);
  grid->addWidget(new QLabel("Hex"), 0, 10, Qt::AlignCenter);
  for (int byteNo = 1; byteNo <= static_cast<int>(kTelegramSize); ++byteNo) {
    grid->addWidget(new QLabel(QString("%1  %2").arg(byteNo).arg(kByteNames[byteNo - 1])), byteNo, 0);
    for (int bit = 0; bit < 8; ++bit) {
      auto* b = bits_[byteNo - 1][bit] = new QToolButton;
      const bool settable = editable && plcSets(byteNo, bit);
      b->setObjectName(QString("%1_%2_%3").arg(prefix).arg(byteNo).arg(bit));
      b->setCheckable(true);
      b->setFixedSize(50, byteNo == 1 ? 32 : 19);   // byte 1 also shows the name of the state
      b->setProperty("readOnlyBit", !settable);
      if (settable) connect(b, &QToolButton::clicked, this, [this, byteNo, bit](bool on) { emit bitToggled(byteNo, bit, on); });
      else b->setAttribute(Qt::WA_TransparentForMouseEvents);
      if (!settable) b->setFocusPolicy(Qt::NoFocus);
      grid->addWidget(b, byteNo, 9 - bit);
    }
    hex_[byteNo - 1] = new QLabel;
    hex_[byteNo - 1]->setStyleSheet("font-family: monospace;");
    grid->addWidget(hex_[byteNo - 1], byteNo, 10, Qt::AlignCenter);
  }
  grid->setRowStretch(static_cast<int>(kTelegramSize) + 1, 1);
  setBytes({});
}

void BitsView::setBytes(const TelegramBytes& bytes) {
  for (std::size_t i = 0; i < kTelegramSize; ++i) {
    for (int bit = 0; bit < 8; ++bit) {
      const bool on = bytes[i] & (1 << bit);
      QString text = on ? "1" : "0";
      if (i == 0) text = QString(bit < 6 ? stateName(static_cast<StateBit>(1 << bit)) : "unused") + "\n" + text;
      bits_[i][bit]->setChecked(on);
      bits_[i][bit]->setText(text);
    }
    hex_[i]->setText(QString("%1").arg(bytes[i], 2, 16, QLatin1Char('0')).toUpper());
  }
}

}  // namespace wm
