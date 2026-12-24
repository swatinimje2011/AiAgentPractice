#include "GUI/SensorTab.h"

#include <QButtonGroup>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QListWidget>
#include <QMessageBox>
#include <QStyle>
#include <QPushButton>
#include <QStackedWidget>
#include <QTableWidget>
#include <QToolButton>
#include <QVBoxLayout>

#include "GUI/AddSensorDialog.h"
#include "GUI/SensorDetailPage.h"
#include "GUI/SensorImages.h"
#include "GUI/ItemTile.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
QString statusText(const ISensor& s) { return s.isConnected() ? "Connected" : "Disconnected"; }

CalibrationLevel levelOf(const ISensor& s) { return CalibrationSession::levelOf(s.calibrationJson()); }

}  // namespace

SensorTab::SensorTab(SensorManager& manager, QWidget* parent) : QWidget(parent), manager_(manager) {
  // ---- overview page ----
  auto* add = new QPushButton("Add Sensor...");
  add->setProperty("primary", true);   // see Theme.h
  tileBtn_ = new QToolButton;
  tileBtn_->setText("Tile View");
  listBtn_ = new QToolButton;
  listBtn_->setText("List View");
  for (auto* b : {tileBtn_, listBtn_}) b->setCheckable(true);
  auto* group = new QButtonGroup(this);  // exclusive: exactly one view active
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
  tiles_->setGridSize(QSize(190, 205));
  tiles_->setSelectionMode(QAbstractItemView::NoSelection);
  tiles_->setResizeMode(QListView::Adjust);
  tiles_->setMovement(QListView::Static);
  tiles_->setSpacing(8);
  tiles_->setEditTriggers(QAbstractItemView::NoEditTriggers);

  table_ = new QTableWidget(0, 7);
  table_->setHorizontalHeaderLabels({"Name", "Type", "Serial number", "Status", "Calibration", "Sensor ID", ""});
  table_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
  table_->horizontalHeader()->setSectionResizeMode(6, QHeaderView::ResizeToContents);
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

  // ---- detail page ----
  detail_ = new SensorDetailPage(manager_);

  pages_ = new QStackedWidget;
  pages_->addWidget(overview);
  pages_->addWidget(detail_);
  auto* lay = new QVBoxLayout(this);
  lay->addWidget(pages_);

  connect(add, &QPushButton::clicked, this, &SensorTab::onAddClicked);
  connect(tileBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(0); });
  connect(listBtn_, &QToolButton::clicked, this, [this] { views_->setCurrentIndex(1); });
  connect(table_, &QTableWidget::cellClicked, this,
          [this](int row, int) { showDetail(table_->item(row, 0)->text()); });
  connect(detail_, &SensorDetailPage::backRequested, this, &SensorTab::showOverview);
  connect(detail_, &SensorDetailPage::calibrationChanged, this, &SensorTab::sensorsChanged);  // -> saved to Sensor.json
  connect(detail_, &SensorDetailPage::renamed, this, [this] {
    refresh();                 // tiles / rows carry the name
    emit sensorsChanged();     // Live View lists sensors by name
  });
  connect(detail_, &SensorDetailPage::connectionChanged, this, [this] {
    refresh();
    emit sensorsChanged();
  });

  refresh();
}

void SensorTab::onAddClicked() {
  AddSensorDialog dlg(manager_, this);
  if (dlg.exec() != QDialog::Accepted) return;

  const auto res = manager_.add(dlg.typeId().toStdString(), dlg.sensorName().toStdString());
  if (!res.ok()) {  // the dialog validates already; this is only a safety net
    QMessageBox::warning(this, "Add Sensor", QString::fromStdString(res.error));
    return;
  }
  refresh();
  emit sensorsChanged();
}

void SensorTab::showDetail(const QString& sensorName) {
  auto s = manager_.find(sensorName.toStdString());
  if (!s) return;
  detail_->showSensor(s);
  pages_->setCurrentIndex(1);
}

void SensorTab::showOverview() {
  refresh();
  pages_->setCurrentIndex(0);
}

void SensorTab::confirmDelete(const QString& name) {
  const auto answer = QMessageBox::question(
      this, "Delete sensor", "Delete sensor '" + name + "'?\nIt will be disconnected and removed.");
  if (answer != QMessageBox::Yes) return;
  manager_.remove(name.toStdString());  // also disconnects it
  refresh();
  emit sensorsChanged();                // Live View drops it if it was streaming
}

void SensorTab::refresh() {
  const auto list = manager_.sensors();
  const QIcon trash_icon = trashIcon();

  tiles_->clear();
  for (const auto& s : list) {
    const QString name = QString::fromStdString(s->name());
    const QString typeId = QString::fromStdString(s->id());

    auto* item = new QListWidgetItem;
    item->setSizeHint(QSize(180, 195));
    tiles_->addItem(item);
    auto* tile = new ItemTile(name, sensorImage(typeId, 96));
    tile->addStatus("Connected", connectionColor(s->isConnected()), statusText(*s));
    if (s->supportsCalibration()) tile->addStatus("Calibrated", calibrationColor(levelOf(*s)), calibrationText(levelOf(*s)));
    tiles_->setItemWidget(item, tile);
    connect(tile, &ItemTile::clicked, this, [this, name] { showDetail(name); });
    connect(tile, &ItemTile::deleteClicked, this, [this, name] { confirmDelete(name); });
  }

  table_->setRowCount(static_cast<int>(list.size()));
  for (int i = 0; i < static_cast<int>(list.size()); ++i) {
    const auto& s = list[i];
    const QString name = QString::fromStdString(s->name());
    auto* nameItem = new QTableWidgetItem(QString::fromStdString(s->name()));
    nameItem->setIcon(QIcon(sensorImage(QString::fromStdString(s->id()), 40)));
    table_->setItem(i, 0, nameItem);
    table_->setItem(i, 1, new QTableWidgetItem(QString::fromStdString(s->displayName())));
    table_->setItem(i, 2, new QTableWidgetItem(QString::fromStdString(s->serialNumber())));
    auto* status = new QTableWidgetItem(statusText(*s));
    status->setForeground(s->isConnected() ? QColor(39, 174, 96) : QColor(220, 53, 69));
    table_->setItem(i, 3, status);
    auto* cal = new QTableWidgetItem(s->supportsCalibration() ? calibrationText(levelOf(*s)) : QString("-"));
    if (s->supportsCalibration()) cal->setForeground(levelOf(*s) == CalibrationLevel::IntrinsicOnly ? QColor(176, 137, 0) : calibrationColor(levelOf(*s)));
    table_->setItem(i, 4, cal);
    table_->setItem(i, 5, new QTableWidgetItem(QString::number(s->sensorId())));

    auto* trash = new QToolButton;
    trash->setObjectName("deleteButton");
    trash->setToolTip("Delete sensor");
    trash->setAutoRaise(true);
    trash->setIcon(trash_icon);
    connect(trash, &QToolButton::clicked, this, [this, name] { confirmDelete(name); });
    table_->setCellWidget(i, 6, trash);
  }
}

}  // namespace wm
