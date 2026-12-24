#pragma once
#include <QCheckBox>
#include <QVariantAnimation>

namespace wm {

/// A check box drawn as a slider button: knob on the left and grey = off, on the right and green = on.
/// A click anywhere on it (or the space bar) switches it; the text stands to the right.
class SlideSwitch : public QCheckBox {
  Q_OBJECT
 public:
  explicit SlideSwitch(const QString& text, QWidget* parent = nullptr);
  QSize sizeHint() const override;
  QSize minimumSizeHint() const override { return sizeHint(); }

 protected:
  void paintEvent(QPaintEvent*) override;
  bool hitButton(const QPoint& pos) const override { return rect().contains(pos); }

 private:
  void slide(bool on);

  double position_ = 0;   // of the knob: 0 = off (left) ... 1 = on (right)
  QVariantAnimation animation_;
};

}  // namespace wm
