#pragma once
#include <QWidget>

#include "Sensor/ISensor.h"

namespace wm {

/// Minimal point-cloud preview: orbit with left mouse drag, zoom with wheel.
/// Colour encodes depth. (PCL's VTK visualizer can replace this later.)
class CloudView : public QWidget {
  Q_OBJECT
 public:
  explicit CloudView(QWidget* parent = nullptr);
  bool hasCloud() const { return cloud_ != nullptr; }

 public slots:
  void setCloud(wm::CloudPtr cloud);
  void clear();
  void setMessage(const QString& text);

 protected:
  void paintEvent(QPaintEvent*) override;
  void mousePressEvent(QMouseEvent*) override;
  void mouseMoveEvent(QMouseEvent*) override;
  void wheelEvent(QWheelEvent*) override;

 private:
  CloudPtr cloud_;
  QString message_ = "No data";
  double yaw_ = 0.0, pitch_ = 0.0, zoom_ = 1.0;
  QPoint last_;
};

}  // namespace wm
