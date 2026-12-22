#pragma once
#include <QColor>
#include <QFrame>
#include <QPixmap>
#include <QString>

class QVBoxLayout;

namespace wm {

/// One tile in a tile view (sensors, communication interfaces): picture, name, and a delete (trash) button.
class ItemTile : public QFrame {
  Q_OBJECT
 public:
  ItemTile(const QString& name, const QPixmap& picture, QWidget* parent = nullptr);

  /// Adds a line below the name: a coloured dot followed by `text` (e.g. green dot + "Connected").
  /// `tooltip` explains the exact state. Lines are listed in the order they were added.
  void addStatus(const QString& text, const QColor& color, const QString& tooltip = QString());

 signals:
  void clicked();        ///< tile (not the trash button) was clicked
  void deleteClicked();  ///< trash button clicked

 protected:
  void mouseReleaseEvent(QMouseEvent* e) override;

 private:
  QVBoxLayout* statusLayout_ = nullptr;
};

}  // namespace wm
