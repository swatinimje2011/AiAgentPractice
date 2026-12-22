#include "GUI/ItemTile.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "GUI/SensorImages.h"

namespace wm {

ItemTile::ItemTile(const QString& name, const QPixmap& picture, QWidget* parent) : QFrame(parent) {
  setObjectName("itemTile");
  setAttribute(Qt::WA_StyledBackground, true);
  setCursor(Qt::PointingHandCursor);
  setStyleSheet("#itemTile { border-radius: 8px; } #itemTile:hover { background: rgba(80,120,200,40); }");

  auto* pic = new QLabel;
  pic->setPixmap(picture);
  pic->setAlignment(Qt::AlignCenter);
  pic->setAttribute(Qt::WA_TransparentForMouseEvents);  // clicks reach the tile

  auto* nameLabel = new QLabel(name);
  nameLabel->setAttribute(Qt::WA_TransparentForMouseEvents);
  nameLabel->setStyleSheet("font-weight: bold;");

  auto* trash = new QToolButton;
  trash->setObjectName("deleteButton");
  trash->setToolTip("Delete");
  trash->setAutoRaise(true);
  trash->setIcon(trashIcon());
  connect(trash, &QToolButton::clicked, this, &ItemTile::deleteClicked);

  auto* row = new QHBoxLayout;
  row->addStretch(1);
  row->addWidget(nameLabel);
  row->addWidget(trash);
  row->addStretch(1);

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pic);
  lay->addLayout(row);
}

void ItemTile::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() == Qt::LeftButton && rect().contains(e->pos())) emit clicked();
  QFrame::mouseReleaseEvent(e);
}

}  // namespace wm
