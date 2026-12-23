#pragma once
#include <QWidget>
#include <array>

#include "Communication/PlcTelegram.h"

class QLabel;
class QToolButton;

namespace wm {

/// One telegram as single bits: a row per byte (1 ... 22), bit 7 on the left, bit 0 on the right.
/// Editable: the bits a PLC sets (state, error state, App ID, Sensor ID) are toggle buttons. The unused ones and the
/// result, which only the application fills in, are always read-only.
class BitsView : public QWidget {
  Q_OBJECT
 public:
  /// Buttons are named <prefix>_<byte>_<bit>, e.g. "out_1_2" = Prepare.
  BitsView(const QString& prefix, bool editable, QWidget* parent = nullptr);
  void setBytes(const TelegramBytes& b);

 signals:
  void bitToggled(int byteNo, int bit, bool on);   ///< by the user

 private:
  std::array<std::array<QToolButton*, 8>, kTelegramSize> bits_;   // [byte - 1][bit]
  std::array<QLabel*, kTelegramSize> hex_;
};

}  // namespace wm
