#include "GUI/ItemTile.h"

#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMouseEvent>
#include <QStyle>
#include <QToolButton>
#include <QVBoxLayout>

#include "GUI/SensorImages.h"
#include "GUI/Theme.h"

namespace wm {

ItemTile::ItemTile(const QString& name, const QPixmap& picture, QWidget* parent) : QFrame(parent) {
  setObjectName("itemTile");
  setAttribute(Qt::WA_StyledBackground, true);
  setCursor(Qt::PointingHandCursor);
  setStyleSheet(QString("#itemTile { background: %1; border: 1px solid %2; border-radius: 8px; } #itemTile:hover { background: %3; border-color: %4; }")
                    .arg(theme::kCard, theme::kBorder, theme::kHover, theme::kAccent));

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

  statusLayout_ = new QVBoxLayout;
  statusLayout_->setSpacing(2);

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pic);
  lay->addLayout(row);
  auto* statusBlock = new QHBoxLayout;   // the lines are left-aligned with each other, the block is centred
  statusBlock->addStretch(1);
  statusBlock->addLayout(statusLayout_);
  statusBlock->addStretch(1);
  lay->addLayout(statusBlock);
  lay->addStretch(1);
}

void ItemTile::addStatus(const QString& text, const QColor& color, const QString& tooltip) {
  auto* line = new QWidget;
  line->setAttribute(Qt::WA_TransparentForMouseEvents);
  line->setObjectName("statusLine");
  line->setToolTip(tooltip);
  auto* dot = new QLabel;
  dot->setObjectName("statusDot");
  dot->setPixmap(dotPixmap(color, 12));
  dot->setProperty("dotColor", color);
  auto* label = new QLabel(text);
  label->setObjectName("statusText");
  auto* h = new QHBoxLayout(line);
  h->setContentsMargins(0, 0, 0, 0);
  h->setSpacing(6);
  h->addWidget(dot);
  h->addWidget(label);
  statusLayout_->addWidget(line, 0, Qt::AlignLeft);
}

void ItemTile::mouseReleaseEvent(QMouseEvent* e) {
  if (e->button() == Qt::LeftButton && rect().contains(e->pos())) emit clicked();
  QFrame::mouseReleaseEvent(e);
}

}  // namespace wm
