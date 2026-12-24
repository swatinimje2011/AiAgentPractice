#include "GUI/ModelTab.h"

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

#include "Application/ApplicationManager.h"
#include "GUI/AddModelDialog.h"
#include "GUI/ItemTile.h"
#include "GUI/ModelDetailPage.h"
#include "GUI/ModelImages.h"
#include "GUI/SensorImages.h"
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
/// The sensor of a model by its (stable) serial number, so a renamed sensor is still found.
QString sensorText(const WheelModel& m, const SensorManager& sensors) {
  if (m.sensorSerial.empty()) return "-";
  for (const auto& s : sensors.sensors())
    if (s->serialNumber() == m.sensorSerial) return QString::fromStdString(s->name());
  return QString::fromStdString(m.sensorSerial) + " (removed)";
}
}  // namespace

ModelTab::ModelTab(ModelManager& models, SensorManager& sensors, ApplicationManager& apps, QWidget* parent)
    : QWidget(parent), models_(models), sensors_(sensors), apps_(apps) {
  auto* add = new QPushButton("Add Model...");
  add->setProperty("primary", true);   // see Theme.h
  add->setObjectName("addModelButton");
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
  tiles_->setGridSize(QSize(190, 190));
  tiles_->setSelectionMode(QAbstractItemView::NoSelection);
  tiles_->setResizeMode(QListView::Adjust);
  tiles_->setMovement(QListView::Static);
  tiles_->setSpacing(8);
  tiles_->setEditTriggers(QAbstractItemView::NoEditTriggers);

  table_ = new QTableWidget(0, 6);
  table_->setHorizontalHeaderLabels({"Name", "Wheel data", "Sensor", "Captured", "Points", ""});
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

  detail_ = new ModelDetailPage(models_, sensors_, apps_);
  pages_ = new QStackedWidget;
  pages_->addWidget(overview);
  pages_->addWidget(detail_);
  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pages_);

  connect(add, &QPushButton::clicked, this, &ModelTab::onAddClicked);
  connect(tileBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(0); });
  connect(listBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(1); });
  connect(table_, &QTableWidget::cellClicked, this, [this](int row, int) { showDetail(table_->item(row, 0)->text()); });
  connect(detail_, &ModelDetailPage::backRequested, this, &ModelTab::showOverview);
  connect(detail_, &ModelDetailPage::modelChanged, this, [this] {
    refresh();
    emit modelsChanged();
  });

  refresh();
}

void ModelTab::onAddClicked() {
  AddModelDialog dlg(models_, this);
  if (dlg.exec() != QDialog::Accepted) return;
  const auto res = models_.add(dlg.modelName().toStdString(), dlg.wheelData());
  if (!res.ok()) {  // the dialog validates already; this is only a safety net
    QMessageBox::warning(this, "Add Model", QString::fromStdString(res.error));
    return;
  }
  refresh();
  emit modelsChanged();
}

void ModelTab::showDetail(const QString& name) {
  auto m = models_.find(name.toStdString());
  if (!m) return;
  detail_->showModel(m);
  pages_->setCurrentIndex(1);
}

void ModelTab::showOverview() {
  refresh();
  pages_->setCurrentIndex(0);
}

void ModelTab::confirmDelete(const QString& name) {
  const auto m = models_.find(name.toStdString());
  if (!m) return;
  QString text = "Delete model '" + name + "'?\nIts captured 3D model is deleted too.";
  const auto users = apps_.usersOf(AppRef::ZeroMeasurement, m->id);
  if (!users.empty()) {
    QStringList names;
    for (const auto& a : users) names << QString::fromStdString(a->name);
    text += "\n\nUsed as ZeroMeasurement by: " + names.join(", ") + " (they will lose it).";
  }
  if (QMessageBox::question(this, "Delete model", text) != QMessageBox::Yes) return;
  apps_.clearReference(AppRef::ZeroMeasurement, m->id);
  models_.remove(name.toStdString());
  refresh();
  emit modelsChanged();
}

void ModelTab::refresh() {
  const auto list = models_.models();

  tiles_->clear();
  for (const auto& m : list) {
    const QString name = QString::fromStdString(m->name);
    auto* item = new QListWidgetItem;
    item->setSizeHint(QSize(180, 180));
    tiles_->addItem(item);
    auto* tile = new ItemTile(name, wheelImage(m->wheel, 84));
    tile->addStatus(m->hasCapture() ? "Valid" : "Invalid", connectionColor(m->hasCapture()),
                    m->hasCapture() ? QString("Captured %1 (%2 points)").arg(QString::fromStdString(m->capturedAt)).arg(m->pointCount)
                                    : QString("Invalid: the model has not been captured yet"));
    tile->setToolTip(QString::fromStdString(describe(m->wheel)));
    tiles_->setItemWidget(item, tile);
    connect(tile, &ItemTile::clicked, this, [this, name] { showDetail(name); });
    connect(tile, &ItemTile::deleteClicked, this, [this, name] { confirmDelete(name); });
  }

  table_->setRowCount(static_cast<int>(list.size()));
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    const auto& m = list[i];
    const QString name = QString::fromStdString(m->name);
    auto* nameItem = new QTableWidgetItem(name);
    nameItem->setIcon(QIcon(wheelImage(m->wheel, 40)));
    table_->setItem(i, 0, nameItem);
    table_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(describe(m->wheel))));
    table_->setItem(i, 2, new QTableWidgetItem(sensorText(*m, sensors_)));
    auto* cap = new QTableWidgetItem(m->hasCapture() ? QString::fromStdString(m->capturedAt) : "Not captured");
    cap->setForeground(m->hasCapture() ? QColor(39, 174, 96) : QColor(220, 53, 69));
    table_->setItem(i, 3, cap);
    table_->setItem(i, 4, new QTableWidgetItem(m->hasCapture() ? QString::number(m->pointCount) : "-"));

    auto* trash = new QToolButton;
    trash->setObjectName("deleteButton");
    trash->setToolTip("Delete model");
    trash->setAutoRaise(true);
    trash->setIcon(trashIcon());
    connect(trash, &QToolButton::clicked, this, [this, name] { confirmDelete(name); });
    table_->setCellWidget(i, 5, trash);
  }
}

}  // namespace wm
