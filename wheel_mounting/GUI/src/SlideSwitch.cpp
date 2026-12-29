#include "GUI/SlideSwitch.h"

#include <QPainter>

namespace wm {

namespace {
constexpr int kWidth = 76, kHeight = 26;   // track
constexpr int kKnobWidth = 42;
constexpr int kMargin = 3;                 // room for the shadow and the focus frame
constexpr int kGap = 10;                   // between track and text
constexpr int kSlideMs = 150;

QColor mix(const QColor& a, const QColor& b, double t) {
  const auto part = [t](int x, int y) { return static_cast<int>(x + (y - x) * t + 0.5); };
  return QColor(part(a.red(), b.red()), part(a.green(), b.green()), part(a.blue(), b.blue()));
}
}  // namespace

SlideSwitch::SlideSwitch(const QString& text, QWidget* parent) : QCheckBox(text, parent) {
  setCursor(Qt::PointingHandCursor);
  animation_.setDuration(kSlideMs);
  animation_.setEasingCurve(QEasingCurve::InOutQuad);
  connect(&animation_, &QVariantAnimation::valueChanged, this, [this](const QVariant& v) {
    position_ = v.toDouble();
    update();
  });
  connect(this, &QCheckBox::toggled, this, &SlideSwitch::slide);
}

QSize SlideSwitch::sizeHint() const {
  const int textWidth = text().isEmpty() ? 0 : kGap + fontMetrics().horizontalAdvance(text());
  return {kWidth + 2 * kMargin + textWidth, qMax(kHeight + 2 * kMargin, fontMetrics().height())};
}

void SlideSwitch::slide(bool on) {
  animation_.stop();
  const double end = on ? 1.0 : 0.0;
  if (!isVisible()) {   // nobody sees it move
    position_ = end;
    return;
  }
  animation_.setStartValue(position_);
  animation_.setEndValue(end);
  animation_.start();
}

void SlideSwitch::paintEvent(QPaintEvent*) {
  QPainter p(this);
  p.setRenderHint(QPainter::Antialiasing);
  if (!isEnabled()) p.setOpacity(0.5);
  const QColor base = mix(QColor(189, 195, 199), QColor(150, 190, 100), position_);   // grey -> green
  const QRectF track(kMargin + 0.5, (height() - kHeight) / 2.0, kWidth - 1, kHeight);

  // Track: recessed, so it is darker at the top.
  QLinearGradient hollow(track.topLeft(), track.bottomLeft());
  hollow.setColorAt(0, base.darker(135));
  hollow.setColorAt(0.35, base.darker(112));
  hollow.setColorAt(1, base.darker(104));
  p.setPen(QPen(base.darker(145), 1));
  p.setBrush(hollow);
  p.drawRoundedRect(track, kHeight / 2.0, kHeight / 2.0);

  // Knob: raised, with a round dent.
  const QRectF knob(track.left() + position_ * (track.width() - kKnobWidth), track.top(), kKnobWidth, kHeight);
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(0, 0, 0, 45));
  p.drawRoundedRect(knob.translated(0, 1.5), kHeight / 2.0, kHeight / 2.0);
  QLinearGradient raised(knob.topLeft(), knob.bottomLeft());
  raised.setColorAt(0, base.lighter(128));
  raised.setColorAt(1, base.lighter(103));
  p.setPen(QPen(base.darker(125), 1));
  p.setBrush(raised);
  p.drawRoundedRect(knob, kHeight / 2.0, kHeight / 2.0);
  const QRectF dent(knob.right() - kHeight + 5, knob.top() + 5, kHeight - 10, kHeight - 10);
  QLinearGradient dentFill(dent.topLeft(), dent.bottomLeft());
  dentFill.setColorAt(0, base.darker(112));
  dentFill.setColorAt(1, base.lighter(118));
  p.setPen(Qt::NoPen);
  p.setBrush(dentFill);
  p.drawEllipse(dent);

  if (hasFocus()) {
    p.setPen(QPen(palette().color(QPalette::Highlight), 1));
    p.setBrush(Qt::NoBrush);
    p.drawRoundedRect(track.adjusted(-2, -2, 2, 2), kHeight / 2.0 + 2, kHeight / 2.0 + 2);
  }

  p.setPen(palette().color(QPalette::WindowText));
  p.drawText(QRectF(track.right() + kGap, 0, width(), height()), Qt::AlignLeft | Qt::AlignVCenter | Qt::TextShowMnemonic, text());
}

}  // namespace wm
