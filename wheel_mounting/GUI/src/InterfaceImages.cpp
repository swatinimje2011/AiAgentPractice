#include "GUI/InterfaceImages.h"

#include <QLinearGradient>
#include <QPainter>

namespace wm {

namespace {

// Illustrations are drawn in a 100x100 coordinate system.
void drawRobotArm(QPainter& p, const QColor& body, bool mirrored) {
  if (mirrored) {
    p.translate(100, 0);
    p.scale(-1, 1);
  }
  const QColor joint(55, 60, 70);
  p.setPen(Qt::NoPen);
  p.setBrush(joint);
  p.drawRoundedRect(QRectF(22, 84, 56, 9), 3, 3);   // floor plate
  p.drawRoundedRect(QRectF(36, 72, 28, 14), 3, 3);  // pedestal

  auto link = [&](QPointF a, QPointF b, double w) {
    p.setPen(QPen(body, w, Qt::SolidLine, Qt::RoundCap));
    p.drawLine(a, b);
  };
  auto knuckle = [&](QPointF c, double r) {
    p.setPen(QPen(Qt::white, 1.5));
    p.setBrush(joint);
    p.drawEllipse(c, r, r);
  };

  const QPointF j1(50, 70), j2(66, 38), j3(34, 22), j4(22, 34);
  link(j1, j2, 13);   // lower arm
  link(j2, j3, 11);   // upper arm
  link(j3, j4, 8);    // wrist
  knuckle(j1, 7);
  knuckle(j2, 6.5);
  knuckle(j3, 6);
  // gripper
  p.setPen(QPen(joint, 3, Qt::SolidLine, Qt::RoundCap));
  p.drawLine(QPointF(22, 34), QPointF(14, 46));
  p.drawLine(QPointF(22, 34), QPointF(28, 47));
}

void drawPlc(QPainter& p) {
  p.setPen(Qt::NoPen);
  p.setBrush(QColor(62, 68, 80));
  p.drawRoundedRect(QRectF(8, 24, 84, 54), 5, 5);  // housing

  p.setBrush(QColor(30, 110, 190));  // CPU module with label
  p.drawRoundedRect(QRectF(13, 29, 22, 44), 3, 3);
  p.setPen(Qt::white);
  QFont f = p.font();
  f.setPixelSize(13);
  f.setBold(true);
  p.setFont(f);
  p.drawText(QRectF(13, 31, 22, 18), Qt::AlignCenter, "64");
  p.setPen(Qt::NoPen);

  for (int i = 0; i < 4; ++i) {  // I/O modules
    const double x = 39 + i * 13;
    p.setBrush(QColor(200, 204, 212));
    p.drawRoundedRect(QRectF(x, 29, 11, 44), 2, 2);
    for (int led = 0; led < 4; ++led) {
      p.setBrush(led % 2 ? QColor(46, 204, 113) : QColor(70, 78, 90));
      p.drawEllipse(QPointF(x + 5.5, 36 + led * 8), 2, 2);
    }
  }
  p.setBrush(QColor(46, 204, 113));  // CPU "run" LED
  p.drawEllipse(QPointF(24, 58), 2.5, 2.5);
}

}  // namespace

QPixmap interfaceImage(const QString& typeId, int size) {
  const QPixmap photo(":/interfaces/" + typeId + ".png");
  if (!photo.isNull()) return photo.scaled(size, size, Qt::KeepAspectRatio, Qt::SmoothTransformation);

  QPixmap pm(size, size);
  pm.fill(Qt::transparent);
  QPainter p(&pm);
  p.setRenderHint(QPainter::Antialiasing);
  p.scale(size / 100.0, size / 100.0);
  if (typeId == "kuka") drawRobotArm(p, QColor(255, 106, 0), false);        // KUKA orange
  else if (typeId == "abb") drawRobotArm(p, QColor(215, 25, 32), true);      // ABB red
  else drawPlc(p);
  return pm;
}

}  // namespace wm
