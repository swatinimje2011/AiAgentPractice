#include "GUI/SensorDetailPage.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTabWidget>
#include <QVBoxLayout>

#include "GUI/CalibrationWidget.h"
#include "GUI/CaptureWidget.h"
#include "GUI/SensorPanel.h"
#include "Sensor/SensorManager.h"

namespace wm {

SensorDetailPage::SensorDetailPage(SensorManager& manager, QWidget* parent)
    : QWidget(parent), manager_(manager) {
  auto* back = new QPushButton("< Back to sensors");
  title_ = new QLabel;
  title_->setStyleSheet("font-size: 18px; font-weight: bold;");
  auto* top = new QHBoxLayout;
  top->addWidget(back);
  top->addWidget(title_, 1);

  name_ = new QLineEdit;
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(SensorManager::kMaxNameLength));
  nameError_ = new QLabel;
  nameError_->setObjectName("nameError");
  nameError_->setStyleSheet("color: #c0392b;");
  type_ = new QLabel;
  serial_ = new QLabel;
  sensorId_ = new QLineEdit;
  sensorId_->setObjectName("sensorIdEdit");
  sensorId_->setMaxLength(5);
  sensorId_->setMaximumWidth(120);
  idError_ = new QLabel;
  idError_->setObjectName("idError");
  idError_->setStyleSheet("color: #c0392b;");
  description_ = new QLabel;
  description_->setWordWrap(true);
  status_ = new QLabel;
  auto* propsTab = new QWidget;
  auto* form = new QFormLayout;
  form->addRow("Name:", name_);
  form->addRow("", nameError_);
  form->addRow("Type:", type_);
  form->addRow("Sensor ID:", sensorId_);
  form->addRow("", idError_);
  form->addRow("Serial number:", serial_);
  form->addRow("Description:", description_);
  form->addRow("Status:", status_);

  toggleBtn_ = new QPushButton;
  toggleBtn_->setProperty("primary", true);   // see Theme.h
  toggleBtn_->setObjectName("toggleConnectionButton");
  toggleBtn_->setMinimumHeight(34);

  panel_ = new SensorPanel;

  auto* propsLay = new QVBoxLayout(propsTab);
  propsLay->addLayout(form);
  propsLay->addWidget(toggleBtn_);
  propsLay->addWidget(panel_);
  propsLay->addStretch(1);

  capture_ = new CaptureWidget;

  tabs_ = new QTabWidget;
  tabs_->addTab(propsTab, "Properties");
  tabs_->addTab(capture_, "Capture");
  calibration_ = new CalibrationWidget;
  tabs_->addTab(calibration_, "Calibration");
  tabs_->setTabVisible(2, false);  // shown only for sensors that support calibration
  connect(calibration_, &CalibrationWidget::calibrationChanged, this, &SensorDetailPage::calibrationChanged);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  lay->addWidget(tabs_, 1);

  connect(back, &QPushButton::clicked, this, &SensorDetailPage::backRequested);
  connect(name_, &QLineEdit::textEdited, this, &SensorDetailPage::onNameEdited);
  connect(name_, &QLineEdit::editingFinished, this, &SensorDetailPage::onNameFinished);
  connect(sensorId_, &QLineEdit::textEdited, this, &SensorDetailPage::onIdEdited);
  connect(sensorId_, &QLineEdit::editingFinished, this, &SensorDetailPage::onIdFinished);
  connect(toggleBtn_, &QPushButton::clicked, this, &SensorDetailPage::onToggleConnection);
  connect(panel_, &SensorPanel::paramsChanged, this, [this](SensorParams p) {
    if (sensor_) sensor_->setParams(p);
  });
}

void SensorDetailPage::showSensor(std::shared_ptr<ISensor> sensor) {
  sensor_ = std::move(sensor);
  if (!sensor_) return;
  const QString name = QString::fromStdString(sensor_->name());
  title_->setText(name);
  {
    QSignalBlocker block(name_);  // loading the stored name is not an edit
    name_->setText(name);
  }
  nameError_->clear();
  type_->setText(QString::fromStdString(sensor_->displayName()));
  {
    QSignalBlocker block(sensorId_);
    sensorId_->setText(QString::number(sensor_->sensorId()));
  }
  idError_->clear();
  serial_->setText(QString::fromStdString(sensor_->serialNumber()));
  description_->setText(QString::fromStdString(sensor_->description()));
  panel_->setParams(sensor_->params());
  capture_->setSensor(sensor_);
  calibration_->setSensor(sensor_);
  tabs_->setTabVisible(2, sensor_->supportsCalibration());
  tabs_->setCurrentIndex(0);
  updateState();
}

// While typing: show why the name would be refused (nothing is applied yet).
void SensorDetailPage::onNameEdited() {
  if (!sensor_) return;
  nameError_->setText(QString::fromStdString(manager_.validateName(name_->text().toStdString(), sensor_.get())));
}

// Enter / focus lost: apply a valid name, revert an invalid one.
void SensorDetailPage::onNameFinished() {
  if (!sensor_) return;
  if (manager_.rename(sensor_, name_->text().toStdString()).empty()) {
    const QString name = QString::fromStdString(sensor_->name());
    name_->setText(name);  // shows the trimmed name
    title_->setText(name);
    nameError_->clear();
    emit renamed();
  } else {
    name_->setText(QString::fromStdString(sensor_->name()));  // revert
    nameError_->clear();
  }
}

// While typing: show why the ID would be refused (nothing is applied yet).
void SensorDetailPage::onIdEdited() {
  if (!sensor_) return;
  idError_->setText(QString::fromStdString(manager_.validateId(sensorId_->text().toStdString(), sensor_.get())));
}

// Enter / focus lost: apply a valid ID, revert an invalid one.
void SensorDetailPage::onIdFinished() {
  if (!sensor_) return;
  const int before = sensor_->sensorId();
  const bool ok = manager_.changeId(sensor_, sensorId_->text().toStdString()).empty();
  sensorId_->setText(QString::number(sensor_->sensorId()));  // the stored ID (reverts an invalid entry)
  idError_->clear();
  if (ok && sensor_->sensorId() != before) emit renamed();    // tiles / lists refresh and the file is saved
}

void SensorDetailPage::updateState() {
  const bool on = sensor_ && sensor_->isConnected();
  status_->setText(on ? "<span style='color:#27ae60;'>&#9679; Connected</span>"
                      : "<span style='color:#dc3545;'>&#9679; Disconnected</span>");
  toggleBtn_->setText(on ? "Disconnect" : "Connect");
  capture_->updateState();
  calibration_->updateState();
}

void SensorDetailPage::onToggleConnection() {
  if (!sensor_) return;
  if (sensor_->isConnected()) {
    sensor_->disconnect();
  } else if (!sensor_->connect()) {
    QMessageBox::warning(this, "Connect", "Could not connect to " + QString::fromStdString(sensor_->name()));
  }
  updateState();
  emit connectionChanged();
}

}  // namespace wm
