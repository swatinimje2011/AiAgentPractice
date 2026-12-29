#include "GUI/ModelImages.h"

#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <cmath>

namespace wm {

namespace {
// Drawn in a 100x100 coordinate system.
void drawWheel(QPainter& p, const WheelData& w, QPointF c, double r) {
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(38, 40, 46));                       // tyre
  p.drawEllipse(c, r, r);
  p.setBrush(QColor(70, 74, 82));                       // tyre shoulder
  p.drawEllipse(c, r * 0.86, r * 0.86);
  QRadialGradient rim(c - QPointF(r * 0.2, r * 0.2), r);
  rim.setColorAt(0, QColor(236, 239, 244));
  rim.setColorAt(1, QColor(146, 152, 164));
  p.setBrush(rim);                                      // rim
  p.drawEllipse(c, r * 0.72, r * 0.72);

  const double pcdR = r * 0.72 * 0.46;                  // bolt circle, to scale with the picture (not with the data)
  p.setPen(QPen(QColor(120, 126, 138), 1));
  p.setBrush(QColor(52, 56, 64));
  p.drawEllipse(c, r * 0.17, r * 0.17);                 // centre bore
  p.setPen(QPen(QColor(120, 126, 138), 1.2));
  for (int i = 0; i < std::max(3, std::min(8, w.boltCount)); ++i) {
    const double a = -M_PI / 2 + 2 * M_PI * i / std::max(3, std::min(8, w.boltCount));
    p.drawEllipse(c + QPointF(pcdR * std::cos(a), pcdR * std::sin(a)), r * 0.055, r * 0.055);
  }
  // spokes hint
  p.setPen(QPen(QColor(120, 126, 138, 120), r * 0.05));
  for (int i = 0; i < 5; ++i) {
    const double a = M_PI / 5 + 2 * M_PI * i / 5;
    p.drawLine(c + QPointF(r * 0.30 * std::cos(a), r * 0.30 * std::sin(a)), c + QPointF(r * 0.66 * std::cos(a), r * 0.66 * std::sin(a)));
  }
}

void canvas(int size, QPainter& p, QPixmap& pm) {
  pm = QPixmap(size, size);
  pm.fill(Qt::transparent);
  p.begin(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 100.0, size / 100.0);
}
}  // namespace

QPixmap wheelImage(const WheelData& wheel, int size) {
  QPixmap pm;
  QPainter p;
  canvas(size, p, pm);
  drawWheel(p, wheel, QPointF(50, 50), 46);
  p.end();
  return pm;
}

QPixmap appImage(int size) {
  QPixmap pm;
  QPainter p;
  canvas(size, p, pm);
  p.setPen(QPen(QColor(120, 128, 142), 1.5));
  QLinearGradient g(0, 8, 0, 92);
  g.setColorAt(0, QColor(250, 251, 253));
  g.setColorAt(1, QColor(222, 227, 236));
  p.setBrush(g);
  p.drawRoundedRect(QRectF(14, 6, 72, 88), 6, 6);       // sheet
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(60, 110, 190));
  p.drawRoundedRect(QRectF(14, 6, 72, 14), 6, 6);       // title bar
  p.setBrush(QColor(170, 178, 192));
  for (int i = 0; i < 3; ++i) p.drawRoundedRect(QRectF(22, 28 + i * 8, 34 - i * 4, 3.5), 1.5, 1.5);   // text lines
  drawWheel(p, WheelData{}, QPointF(62, 72), 17);
  p.end();
  return pm;
}

}  // namespace wm
