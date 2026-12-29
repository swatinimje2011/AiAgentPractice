#include "GUI/CloudView.h"

#include <QColor>
#include <QMouseEvent>
#include <QPainter>
#include <QWheelEvent>
#include <algorithm>
#include <cmath>

#include "GUI/Theme.h"

namespace wm {

CloudView::CloudView(QWidget* parent) : QWidget(parent) {
  setMinimumSize(480, 360);
  setAutoFillBackground(true);
  QPalette p = palette();
  p.setColor(QPalette::Window, QColor(theme::kViewDark));
  setPalette(p);
}

void CloudView::setCloud(CloudPtr c) {
  cloud_ = std::move(c);
  update();
}

void CloudView::setMessage(const QString& text) {
  message_ = text;
  update();
}

void CloudView::clear() {
  cloud_.reset();
  update();
}

void CloudView::paintEvent(QPaintEvent*) {
  QPainter g(this);
  if (!cloud_ || cloud_->empty()) {
    g.setPen(QColor(150, 150, 150));
    g.drawText(rect(), Qt::AlignCenter, message_);
    return;
  }
  // Orbit around the scene centre (wheel is ~0.8 m ahead).
  const double cy = std::cos(yaw_), sy = std::sin(yaw_);
  const double cp = std::cos(pitch_), sp = std::sin(pitch_);
  const double cz = 0.8;
  const double scale = zoom_ * std::min(width(), height()) / 0.8;

  for (const auto& pt : *cloud_) {
    double x = pt.x, y = pt.y, z = pt.z - cz;
    double x1 = cy * x + sy * z, z1 = -sy * x + cy * z;
    double y2 = cp * y - sp * z1, z2 = sp * y + cp * z1;
    const double depth = pt.z;  // colour by sensor depth
    const double t = std::clamp((depth - 0.6) / 0.5, 0.0, 1.0);
    g.setPen(QColor::fromHsvF(0.66 * t, 0.9, 1.0));
    g.drawPoint(QPointF(width() / 2.0 + x1 * scale, height() / 2.0 + y2 * scale));
    (void)z2;
  }
  g.setPen(QColor(200, 200, 200));
  g.drawText(8, 16, QString("%1 points").arg(cloud_->size()));
}

void CloudView::mousePressEvent(QMouseEvent* e) { last_ = e->pos(); }

void CloudView::mouseMoveEvent(QMouseEvent* e) {
  if (e->buttons() & Qt::LeftButton) {
    yaw_ += (e->pos().x() - last_.x()) * 0.01;
    pitch_ += (e->pos().y() - last_.y()) * 0.01;
    last_ = e->pos();
    update();
  }
}

void CloudView::wheelEvent(QWheelEvent* e) {
  zoom_ = std::clamp(zoom_ * (e->angleDelta().y() > 0 ? 1.1 : 0.9), 0.2, 10.0);
  update();
}

}  // namespace wm
