#pragma once
#include <QFrame>
#include <QPixmap>
#include <QString>

namespace wm {

/// One tile in a tile view (sensors, communication interfaces): picture, name, and a delete (trash) button.
class ItemTile : public QFrame {
  Q_OBJECT
 public:
  ItemTile(const QString& name, const QPixmap& picture, QWidget* parent = nullptr);

 signals:
  void clicked();        ///< tile (not the trash button) was clicked
  void deleteClicked();  ///< trash button clicked

 protected:
  void mouseReleaseEvent(QMouseEvent* e) override;
};

}  // namespace wm
