#include "GUI/AppTab.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>

#include "Application/ApplicationManager.h"
#include "Communication/CommInterfaceManager.h"
#include "GUI/AddAppDialog.h"
#include "GUI/AppDetailPage.h"
#include "GUI/ItemTile.h"
#include "GUI/ModelImages.h"
#include "GUI/SensorImages.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
// Each App refers to a sensor / interface by name. When one is renamed or removed the Apps follow:
// compare the objects with the names seen last time (the object identity survives a rename).
template <class Ptr>
bool syncReferences(std::vector<std::pair<Ptr, std::string>>& snapshot, const std::vector<Ptr>& current, ApplicationManager& apps,
                    AppRef kind) {
  bool changed = false;
  for (const auto& [obj, oldName] : snapshot) {
    if (std::find(current.begin(), current.end(), obj) == current.end()) changed |= apps.clearReference(kind, oldName) > 0;
    else if (obj->name() != oldName) changed |= apps.renameReference(kind, oldName, obj->name()) > 0;
  }
  snapshot.clear();
  for (const auto& o : current) snapshot.emplace_back(o, o->name());
  return changed;
}

QString orDash(const QString& s) { return s.isEmpty() ? QString("-") : s; }
}  // namespace

AppTab::AppTab(ApplicationManager& apps, ModelManager& models, SensorManager& sensors, CommInterfaceManager& interfaces,
               QWidget* parent)
    : QWidget(parent), apps_(apps), models_(models), sensors_(sensors), interfaces_(interfaces) {
  for (const auto& s : sensors_.sensors()) sensorSnapshot_.emplace_back(s, s->name());
  for (const auto& i : interfaces_.interfaces()) interfaceSnapshot_.emplace_back(i, i->name());

  auto* add = new QPushButton("Add App...");
  add->setProperty("primary", true);   // see Theme.h
  add->setObjectName("addAppButton");
  tileBtn_ = new QToolButton;
  tileBtn_->setText("Tile View");
  listBtn_ = new QToolButton;
  listBtn_->setText("List View");
  for (auto* b : {tileBtn_, listBtn_}) b->setCheckable(true);
  auto* group = new QButtonGroup(this);
  group->addButton(tileBtn_);
  group->addButton(listBtn_);
  tileBtn_->setChecked(true);

  auto* bar = new QHBoxLayout;
  bar->addWidget(add);
  bar->addStretch(1);
  bar->addWidget(tileBtn_);
  bar->addWidget(listBtn_);

  tiles_ = new QListWidget;
  tiles_->setViewMode(QListView::IconMode);
  tiles_->setGridSize(QSize(200, 220));
  tiles_->setSelectionMode(QAbstractItemView::NoSelection);
  tiles_->setResizeMode(QListView::Adjust);
  tiles_->setMovement(QListView::Static);
  tiles_->setSpacing(8);
  tiles_->setEditTriggers(QAbstractItemView::NoEditTriggers);

  table_ = new QTableWidget(0, 6);
  table_->setHorizontalHeaderLabels({"Name", "ZeroMeasurement", "Sensor", "Communication interface", "App ID", ""});
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(5, QHeaderView::ResizeToContents);
  table_->setIconSize(QSize(40, 40));
  table_->verticalHeader()->setDefaultSectionSize(48);
  table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  table_->setSelectionBehavior(QAbstractItemView::SelectRows);
  table_->setSelectionMode(QAbstractItemView::SingleSelection);

  views_ = new QStackedWidget;
  views_->addWidget(tiles_);
  views_->addWidget(table_);

  auto* overview = new QWidget;
  auto* ovLay = new QVBoxLayout(overview);
  ovLay->addLayout(bar);
  ovLay->addWidget(views_, 1);

  detail_ = new AppDetailPage(apps_, models_, sensors_, interfaces_);
  pages_ = new QStackedWidget;
  pages_->addWidget(overview);
  pages_->addWidget(detail_);
  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pages_);

  connect(add, &QPushButton::clicked, this, &AppTab::onAddClicked);
  connect(tileBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(0); });
  connect(listBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(1); });
  connect(table_, &QTableWidget::cellClicked, this, [this](int row, int) { showDetail(table_->item(row, 0)->text()); });
  connect(detail_, &AppDetailPage::backRequested, this, &AppTab::showOverview);
  connect(detail_, &AppDetailPage::appChanged, this, [this] {
    refresh();
    emit appsChanged();
  });

  refresh();
}

void AppTab::onSensorsChanged() {
  const bool changed = syncReferences(sensorSnapshot_, sensors_.sensors(), apps_, AppRef::Sensor);
  refresh();
  if (changed) emit appsChanged();
}

void AppTab::onInterfacesChanged() {
  const bool changed = syncReferences(interfaceSnapshot_, interfaces_.interfaces(), apps_, AppRef::Interface);
  refresh();
  if (changed) emit appsChanged();
}

void AppTab::onWorkflowUpdated() { detail_->onWorkflowUpdated(); }

void AppTab::onAddClicked() {
  AddAppDialog dlg(apps_, this);
  if (dlg.exec() != QDialog::Accepted) return;
  const auto res = apps_.add(dlg.appName().toStdString());
  if (!res.ok()) {  // the dialog validates already; this is only a safety net
    QMessageBox::warning(this, "Add App", QString::fromStdString(res.error));
    return;
  }
  refresh();
  emit appsChanged();
}

void AppTab::showDetail(const QString& name) {
  auto a = apps_.find(name.toStdString());
  if (!a) return;
  detail_->showApp(a);
  pages_->setCurrentIndex(1);
}

void AppTab::showOverview() {
  refresh();
  pages_->setCurrentIndex(0);
}

void AppTab::confirmDelete(const QString& name) {
  if (QMessageBox::question(this, "Delete App", "Delete App '" + name + "'?\nThe model, sensor and interface it uses are not affected.") !=
      QMessageBox::Yes)
    return;
  apps_.remove(name.toStdString());
  refresh();
  emit appsChanged();
}

void AppTab::refresh() {
  const auto list = apps_.apps();
  tiles_->clear();
  for (const auto& a : list) {
    const QString name = QString::fromStdString(a->name);
    const auto model = models_.findById(a->zeroMeasurementModelId);
    const bool zeroOk = model && model->hasCapture();
    const bool sensorOk = !a->sensorName.empty() && sensors_.find(a->sensorName);
    const bool ifaceOk = !a->interfaceName.empty() && interfaces_.find(a->interfaceName);

    auto* item = new QListWidgetItem;
    item->setSizeHint(QSize(190, 210));
    tiles_->addItem(item);
    auto* tile = new ItemTile(name, appImage(84));
    tile->addStatus("ZeroMeasurement", connectionColor(zeroOk), zeroOk ? QString::fromStdString(model->name) : QString("Not set"));
    tile->addStatus("Sensor", connectionColor(sensorOk), sensorOk ? QString::fromStdString(a->sensorName) : QString("Not set"));
    tile->addStatus("Interface", connectionColor(ifaceOk), ifaceOk ? QString::fromStdString(a->interfaceName) : QString("Not set"));
    tiles_->setItemWidget(item, tile);
    connect(tile, &ItemTile::clicked, this, [this, name] { showDetail(name); });
    connect(tile, &ItemTile::deleteClicked, this, [this, name] { confirmDelete(name); });
  }

  table_->setRowCount(static_cast<int>(list.size()));
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    const auto& a = list[i];
    const QString name = QString::fromStdString(a->name);
    const auto model = models_.findById(a->zeroMeasurementModelId);
    auto* nameItem = new QTableWidgetItem(name);
    nameItem->setIcon(QIcon(appImage(40)));
    table_->setItem(i, 0, nameItem);
    table_->setItem(i, 1, new QTableWidgetItem(model && model->hasCapture() ? QString::fromStdString(model->name) : "-"));
    table_->setItem(i, 2, new QTableWidgetItem(orDash(QString::fromStdString(a->sensorName))));
    table_->setItem(i, 3, new QTableWidgetItem(orDash(QString::fromStdString(a->interfaceName))));
    table_->setItem(i, 4, new QTableWidgetItem(QString::number(a->id)));

    auto* trash = new QToolButton;
    trash->setObjectName("deleteButton");
    trash->setToolTip("Delete App");
    trash->setAutoRaise(true);
    trash->setIcon(trashIcon());
    connect(trash, &QToolButton::clicked, this, [this, name] { confirmDelete(name); });
    table_->setCellWidget(i, 5, trash);
  }
}

}  // namespace wm
