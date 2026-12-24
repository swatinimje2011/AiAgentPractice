#include "GUI/AppDetailPage.h"

#include <QComboBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

#include "Communication/CommInterfaceManager.h"
#include "GUI/CloudView.h"
#include "GUI/ModelDetailPage.h"   // sensorReadiness
#include "Model/ModelManager.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
const char* const kNotSet = "(not set)";

/// Select the entry whose user data equals `value` (case-insensitive), else the first one ("not set").
void selectData(QComboBox* c, const QString& value) {
  int index = 0;
  if (!value.isEmpty())
    for (int i = 1; i < c->count(); ++i)
      if (c->itemData(i).toString().compare(value, Qt::CaseInsensitive) == 0) index = i;
  c->setCurrentIndex(index);
}
}  // namespace

AppDetailPage::AppDetailPage(ApplicationManager& apps, ModelManager& models, SensorManager& sensors,
                             CommInterfaceManager& interfaces, QWidget* parent)
    : QWidget(parent), apps_(apps), models_(models), sensors_(sensors), interfaces_(interfaces) {
  auto* back = new QPushButton("< Back to apps");
  title_ = new QLabel;
  title_->setStyleSheet("font-size: 18px; font-weight: bold;");
  auto* top = new QHBoxLayout;
  top->addWidget(back);
  top->addWidget(title_, 1);

  name_ = new QLineEdit;
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(ApplicationManager::kMaxNameLength));
  nameError_ = new QLabel;
  nameError_->setObjectName("nameError");
  nameError_->setStyleSheet("color: #c0392b;");
  appId_ = new QLineEdit;
  appId_->setObjectName("appIdEdit");
  appId_->setMaxLength(5);
  appId_->setMaximumWidth(120);
  idError_ = new QLabel;
  idError_->setObjectName("idError");
  idError_->setStyleSheet("color: #c0392b;");

  zeroCombo_ = new QComboBox;
  zeroCombo_->setObjectName("zeroMeasurementCombo");
  sensorCombo_ = new QComboBox;
  sensorCombo_->setObjectName("sensorCombo");
  interfaceCombo_ = new QComboBox;
  interfaceCombo_->setObjectName("interfaceCombo");
  zeroInfo_ = new QLabel;
  zeroInfo_->setObjectName("zeroInfo");
  zeroInfo_->setWordWrap(true);
  view_ = new CloudView;

  auto* form = new QFormLayout;
  form->addRow("App ID:", appId_);
  form->addRow("", idError_);
  form->addRow("Name:", name_);
  form->addRow("", nameError_);
  form->addRow("ZeroMeasurement (3D wheel model):", zeroCombo_);
  form->addRow("", zeroInfo_);
  form->addRow("Sensor:", sensorCombo_);
  form->addRow("Communication interface:", interfaceCombo_);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  lay->addLayout(form);
  lay->addWidget(view_, 1);

  connect(back, &QPushButton::clicked, this, &AppDetailPage::backRequested);
  connect(name_, &QLineEdit::textEdited, this, &AppDetailPage::onNameEdited);
  connect(name_, &QLineEdit::editingFinished, this, &AppDetailPage::onNameFinished);
  connect(appId_, &QLineEdit::textEdited, this, &AppDetailPage::onIdEdited);
  connect(appId_, &QLineEdit::editingFinished, this, &AppDetailPage::onIdFinished);
  connect(zeroCombo_, &QComboBox::activated, this, &AppDetailPage::onZeroMeasurementSelected);
  connect(sensorCombo_, &QComboBox::activated, this, &AppDetailPage::onSensorSelected);
  connect(interfaceCombo_, &QComboBox::activated, this, &AppDetailPage::onInterfaceSelected);
}

void AppDetailPage::showApp(std::shared_ptr<AppItem> app) {
  app_ = std::move(app);
  if (!app_) return;
  const QString name = QString::fromStdString(app_->name);
  title_->setText(name);
  {
    QSignalBlocker block(name_);
    name_->setText(name);
  }
  nameError_->clear();
  {
    QSignalBlocker block(appId_);
    appId_->setText(QString::number(app_->id));
  }
  idError_->clear();
  rebuildCombos();
}

void AppDetailPage::showEvent(QShowEvent* e) {
  QWidget::showEvent(e);
  if (app_) rebuildCombos();
}

void AppDetailPage::rebuildCombos() {
  if (!app_) return;
  QSignalBlocker b1(zeroCombo_), b2(sensorCombo_), b3(interfaceCombo_);

  zeroCombo_->clear();
  zeroCombo_->addItem(kNotSet, QString());
  for (const auto& m : models_.models())
    if (m->hasCapture()) zeroCombo_->addItem(QString::fromStdString(m->name), QString::fromStdString(m->id));   // only captured models
  const QString id = QString::fromStdString(app_->zeroMeasurementModelId);
  int idx = 0;
  for (int i = 1; i < zeroCombo_->count(); ++i) if (zeroCombo_->itemData(i).toString() == id) idx = i;
  zeroCombo_->setCurrentIndex(idx);

  sensorCombo_->clear();
  sensorCombo_->addItem(kNotSet, QString());
  for (const auto& s : sensors_.sensors()) {
    // Only sensors that are connected and calibrated are offered. The sensor this App already uses stays
    // visible (marked) so the page never hides the saved choice.
    const bool ready = sensorReadiness(s.get()).ok();
    const bool current = QString::fromStdString(s->name()).compare(QString::fromStdString(app_->sensorName), Qt::CaseInsensitive) == 0;
    if (!ready && !current) continue;
    const QString name = QString::fromStdString(s->name());
    sensorCombo_->addItem(ready ? name : name + "  (not connected or not calibrated)", name);
  }
  selectData(sensorCombo_, QString::fromStdString(app_->sensorName));

  interfaceCombo_->clear();
  interfaceCombo_->addItem(kNotSet, QString());
  for (const auto& i : interfaces_.interfaces()) {
    // Same rule as for sensors: only connected interfaces, plus the one this App already uses (marked).
    const QString name = QString::fromStdString(i->name());
    const bool current = name.compare(QString::fromStdString(app_->interfaceName), Qt::CaseInsensitive) == 0;
    if (!i->isConnected() && !current) continue;
    interfaceCombo_->addItem(i->isConnected() ? name : name + "  (not connected)", name);
  }
  selectData(interfaceCombo_, QString::fromStdString(app_->interfaceName));

  refreshPreview();
}

bool AppDetailPage::isReset() const {
  const auto item = app_ && !app_->interfaceName.empty() ? interfaces_.find(app_->interfaceName) : nullptr;
  return item && item->isConnected() && decode(item->output()).state == kReset;
}

void AppDetailPage::onWorkflowUpdated() {
  if (!app_ || !isVisible()) return;   // showEvent() catches up
  if (isReset() || cleared_) refreshPreview();
}

void AppDetailPage::refreshPreview() {
  showPreview();
  cleared_ = isReset();
  if (!cleared_ || !view_->hasCloud()) return;   // without a cloud its message says why
  view_->clear();
  view_->setMessage("Reset - the ZeroMeasurement is shown again with the next command");
}

void AppDetailPage::showPreview() {
  const auto model = app_ ? models_.findById(app_->zeroMeasurementModelId) : nullptr;
  if (!model || !model->hasCapture()) {
    zeroInfo_->setText("No ZeroMeasurement chosen: pick one of the captured models.");
    view_->clear();
    view_->setMessage("No ZeroMeasurement");
    return;
  }
  zeroInfo_->setText(QString::fromStdString(describe(model->wheel)) + "  -  " + QString::number(model->pointCount) +
                     " points, captured " + QString::fromStdString(model->capturedAt));
  if (auto c = models_.cloud(model)) view_->setCloud(c);
  else { view_->clear(); view_->setMessage("The saved cloud file is missing or unreadable"); }
}

void AppDetailPage::onNameEdited() {
  if (!app_) return;
  nameError_->setText(QString::fromStdString(apps_.validateName(name_->text().toStdString(), app_.get())));
}

void AppDetailPage::onNameFinished() {
  if (!app_) return;
  if (apps_.rename(app_, name_->text().toStdString()).empty()) {
    const QString name = QString::fromStdString(app_->name);
    name_->setText(name);
    title_->setText(name);
    nameError_->clear();
    emit appChanged();
  } else {
    name_->setText(QString::fromStdString(app_->name));
    nameError_->clear();
  }
}

void AppDetailPage::onIdEdited() {
  if (!app_) return;
  idError_->setText(QString::fromStdString(apps_.validateId(appId_->text().toStdString(), app_.get())));
}

void AppDetailPage::onIdFinished() {
  if (!app_) return;
  const int before = app_->id;
  const bool ok = apps_.changeId(app_, appId_->text().toStdString()).empty();
  appId_->setText(QString::number(app_->id));  // the stored ID (reverts an invalid entry)
  idError_->clear();
  if (ok && app_->id != before) emit appChanged();
}

void AppDetailPage::onZeroMeasurementSelected() {
  if (!app_) return;
  apps_.setZeroMeasurement(app_, zeroCombo_->currentData().toString().toStdString());
  showPreview();   // also after a Reset: the user wants to see the choice
  emit appChanged();
}

void AppDetailPage::onSensorSelected() {
  if (!app_) return;
  apps_.setSensor(app_, sensorCombo_->currentData().toString().toStdString());
  emit appChanged();
}

void AppDetailPage::onInterfaceSelected() {
  if (!app_) return;
  apps_.setInterface(app_, interfaceCombo_->currentData().toString().toStdString());
  refreshPreview();
  emit appChanged();
}

}  // namespace wm
