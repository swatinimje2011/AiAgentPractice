#include "GUI/SensorImages.h"

#include <QLinearGradient>
#include <QPainter>
#include <QPainterPath>

namespace wm {

namespace {

// Both illustrations are drawn in a 100x100 coordinate system.
void drawEnsensoStyleCamera(QPainter& p) {
  p.setPen(Qt::NoPen);
  // aluminium housing
  QLinearGradient body(0, 30, 0, 70);
  body.setColorAt(0, QColor(232, 234, 238));
  body.setColorAt(1, QColor(140, 144, 152));
  p.setBrush(body);
  p.drawRoundedRect(QRectF(3, 32, 94, 38), 7, 7);
  // black front panel
  p.setBrush(QColor(32, 35, 42));
  p.drawRoundedRect(QRectF(7, 36, 86, 30), 5, 5);
  // mounting foot
  p.setBrush(QColor(110, 114, 122));
  p.drawRoundedRect(QRectF(40, 69, 20, 7), 2, 2);

  auto lens = [&p](QPointF c, double r, QColor tint) {
    p.setBrush(QColor(78, 82, 92));
    p.drawEllipse(c, r + 2, r + 2);
    p.setBrush(QColor(12, 15, 24));
    p.drawEllipse(c, r, r);
    p.setBrush(tint);
    p.drawEllipse(c, r * 0.6, r * 0.6);
    p.setBrush(QColor(255, 255, 255, 150));
    p.drawEllipse(QPointF(c.x() - r * 0.3, c.y() - r * 0.3), r * 0.16, r * 0.16);
  };
  lens({21, 51}, 10, QColor(40, 70, 120));   // left camera
  lens({79, 51}, 10, QColor(40, 70, 120));   // right camera
  lens({50, 51}, 6.5, QColor(140, 60, 50));  // pattern projector
}

void drawLidar(QPainter& p) {
  p.setPen(Qt::NoPen);
  // base plate
  p.setBrush(QColor(70, 74, 82));
  p.drawRoundedRect(QRectF(24, 82, 52, 8), 3, 3);
  // cylindrical body
  QLinearGradient body(26, 0, 74, 0);
  body.setColorAt(0, QColor(50, 54, 62));
  body.setColorAt(0.35, QColor(135, 140, 150));
  body.setColorAt(1, QColor(45, 49, 57));
  p.setBrush(body);
  p.drawRoundedRect(QRectF(26, 20, 48, 64), 8, 8);
  // optical window band
  p.setBrush(QColor(22, 25, 32));
  p.drawRect(QRectF(26, 38, 48, 26));
  p.setBrush(QColor(255, 255, 255, 40));
  p.drawRect(QRectF(26, 40, 48, 3));
  p.setBrush(QColor(240, 140, 30));  // accent ring
  p.drawRect(QRectF(26, 34, 48, 3));
  // top cap
  p.setBrush(QColor(95, 99, 108));
  p.drawEllipse(QRectF(26, 12, 48, 16));
}

}  // namespace

QPixmap sensorImage(const QString& typeId, int size) {
  const QPixmap photo(":/sensors/" + typeId + ".png");
  if (!photo.isNull()) return photo.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);

  QPixmap pm(size, size);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 100.0, size / 100.0);
  if (typeId == "sim_lidar") drawLidar(p);
  else drawEnsensoStyleCamera(p);  // default look: stereo camera
  return pm;
}

QPixmap withStatusDot(const QPixmap& base, bool connected) {
  QPixmap pm = base;
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  const double d = pm.width() * 0.24;
  p.setPen(QPen(Qt::white, std::max(1.5, pm.width() * 0.02)));
  p.setBrush(connected ? QColor(46, 204, 113) : QColor(220, 53, 69));
  p.drawEllipse(QRectF(pm.width() - d - 2, 2, d, d));
  return pm;
}

QIcon trashIcon() {
  const int size = 64;
  QPixmap pm(size, size);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 100.0, size / 100.0);

  const QColor ink(90, 96, 108);
  p.setPen(Qt::NoPen);
  p.setBrush(ink);
  p.drawRoundedRect(QRectF(36, 8, 28, 10), 4, 4);    // handle
  p.drawRoundedRect(QRectF(14, 18, 72, 10), 4, 4);   // lid

  QPainterPath bin;                                    // tapered bin body
  bin.moveTo(22, 32);
  bin.lineTo(78, 32);
  bin.lineTo(73, 88);
  bin.quadTo(72, 93, 67, 93);
  bin.lineTo(33, 93);
  bin.quadTo(28, 93, 27, 88);
  bin.closeSubpath();
  p.drawPath(bin);

  p.setPen(QPen(Qt::white, 5, Qt::SolidLine, Qt::RoundCap));  // slots
  for (double x : {38.0, 50.0, 62.0}) p.drawLine(QPointF(x, 42), QPointF(x, 80));
  return QIcon(pm);
}

}  // namespace wm
