#include "GUI/CommunicationTab.h"

#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

#include "Communication/CommInterfaceFactory.h"
#include "Communication/CommInterfaceManager.h"
#include "GUI/AddItemDialog.h"
#include "GUI/CommunicationDetailPage.h"
#include "GUI/InterfaceImages.h"
#include "GUI/SensorImages.h"  // connectionColor
#include "GUI/ItemTile.h"

namespace wm {

CommunicationTab::CommunicationTab(CommInterfaceManager& manager, WorkflowRunner* runner, QWidget* parent)
    : QWidget(parent), manager_(manager) {
  auto* add = new QPushButton("Add Interface...");
  add->setProperty("primary", true);   // see Theme.h
  add->setObjectName("addInterfaceButton");

  tiles_ = new QListWidget;
  tiles_->setViewMode(QListView::IconMode);
  tiles_->setGridSize(QSize(190, 185));
  tiles_->setResizeMode(QListView::Adjust);
  tiles_->setMovement(QListView::Static);
  tiles_->setSpacing(8);
  tiles_->setSelectionMode(QAbstractItemView::NoSelection);
  tiles_->setEditTriggers(QAbstractItemView::NoEditTriggers);

  auto* overview = new QWidget;
  auto* ovLay = new QVBoxLayout(overview);
  ovLay->addWidget(add, 0, Qt::AlignLeft);
  ovLay->addWidget(tiles_, 1);

  detail_ = new CommunicationDetailPage(manager_, runner);
  pages_ = new QStackedWidget;
  pages_->addWidget(overview);
  pages_->addWidget(detail_);
  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pages_);

  connect(detail_, &CommunicationDetailPage::backRequested, this, &CommunicationTab::showOverview);
  connect(detail_, &CommunicationDetailPage::connectionChanged, this, [this] {
    refresh();                 // tiles carry the status dot
    emit interfacesChanged();
  });
  connect(detail_, &CommunicationDetailPage::portChanged, this, &CommunicationTab::interfacesChanged);
  connect(detail_, &CommunicationDetailPage::renamed, this, [this] {
    refresh();                 // tiles carry the name
    emit interfacesChanged();
  });
  connect(add, &QPushButton::clicked, this, &CommunicationTab::onAddClicked);
  refresh();
}

void CommunicationTab::onAddClicked() {
  std::vector<ItemType> types;
  for (const auto& e : CommInterfaceFactory::instance().available()) {
    const QString id = QString::fromStdString(e.id);
    types.push_back({id, QString::fromStdString(e.displayName), QString::fromStdString(e.description),
                     interfaceImage(id, 72)});
  }
  AddItemDialog dlg("Add Communication Interface", "Available interfaces:", std::move(types),
                    [this](const std::string& n) { return manager_.validateName(n); },
                    [this](const std::string& typeId) { return manager_.suggestName(typeId); }, this);
  if (dlg.exec() != QDialog::Accepted) return;

  const auto res = manager_.add(dlg.typeId().toStdString(), dlg.itemName().toStdString());
  if (!res.ok()) {  // the dialog validates already; this is only a safety net
    QMessageBox::warning(this, "Add Interface", QString::fromStdString(res.error));
    return;
  }
  refresh();
  emit interfacesChanged();
}

void CommunicationTab::showDetail(const QString& name) {
  auto i = manager_.find(name.toStdString());
  if (!i) return;
  detail_->showInterface(i);
  pages_->setCurrentIndex(1);
}

void CommunicationTab::onConnectionLost() {
  refresh();
  detail_->updateState();
  emit interfacesChanged();
}

void CommunicationTab::showOverview() { pages_->setCurrentIndex(0); }

void CommunicationTab::confirmDelete(const QString& name) {
  const auto answer = QMessageBox::question(this, "Delete interface", "Delete interface '" + name + "'?");
  if (answer != QMessageBox::Yes) return;
  manager_.remove(name.toStdString());
  refresh();
  emit interfacesChanged();
}

void CommunicationTab::refresh() {
  tiles_->clear();
  for (const auto& i : manager_.interfaces()) {
    const QString name = QString::fromStdString(i->name());
    auto* item = new QListWidgetItem;
    item->setSizeHint(QSize(180, 175));
    tiles_->addItem(item);
    auto* tile = new ItemTile(name, interfaceImage(QString::fromStdString(i->id()), 96));
    tile->addStatus("Connected", connectionColor(i->isConnected()), i->isConnected() ? "Connected" : "Disconnected");
    tile->setToolTip(QString::fromStdString(i->displayName()));
    tiles_->setItemWidget(item, tile);
    connect(tile, &ItemTile::clicked, this, [this, name] { showDetail(name); });
    connect(tile, &ItemTile::deleteClicked, this, [this, name] { confirmDelete(name); });
  }
}

}  // namespace wm
