#include "GUI/ModelDetailPage.h"

#include <QComboBox>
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

#include "Application/ApplicationManager.h"
#include "Calibration/CalibrationSession.h"
#include "GUI/CloudView.h"
#include "GUI/SensorImages.h"
#include "GUI/WheelDataForm.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
WheelSpec specOf(const WheelData& w) {
  WheelSpec s;
  s.rimDiameterInch = w.rimDiameterInch;
  s.boltCount = w.boltCount;
  s.boltCirclePcdMm = w.boltCirclePcdMm;
  s.boltHoleDiameterMm = w.boltHoleDiameterMm;
  s.centreBoreMm = w.centreBoreMm;
  return s;
}

CalibrationLevel levelOf(const ISensor& s) { return CalibrationSession::levelOf(s.calibrationJson()); }

/// "Connected" / "Calibrated" line of the Capture tab: coloured dot + text.
QLabel* dotLabel() {
  auto* l = new QLabel;
  l->setFixedSize(14, 14);
  return l;
}
}  // namespace

SensorReadiness sensorReadiness(const ISensor* s) {
  SensorReadiness r;
  if (!s) { r.problem = "Select a sensor for this model."; return r; }
  r.connected = s->isConnected();
  r.calibrated = !s->supportsCalibration() || levelOf(*s) == CalibrationLevel::Full;
  if (!r.connected) r.problem = "The sensor is not connected: connect it on the Sensor page first.";
  else if (!r.calibrated)
    r.problem = levelOf(*s) == CalibrationLevel::IntrinsicOnly
                    ? "The sensor is only intrinsic calibrated: finish the hand-eye calibration on the Sensor page first."
                    : "The sensor is not calibrated: calibrate it on the Sensor page first.";
  return r;
}

ModelDetailPage::ModelDetailPage(ModelManager& models, SensorManager& sensors, ApplicationManager& apps, QWidget* parent)
    : QWidget(parent), models_(models), sensors_(sensors), apps_(apps) {
  auto* back = new QPushButton("< Back to models");
  title_ = new QLabel;
  title_->setStyleSheet("font-size: 18px; font-weight: bold;");
  auto* top = new QHBoxLayout;
  top->addWidget(back);
  top->addWidget(title_, 1);

  // ---- Properties tab ----
  name_ = new QLineEdit;
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(ModelManager::kMaxNameLength));
  nameError_ = new QLabel;
  nameError_->setObjectName("nameError");
  nameError_->setStyleSheet("color: #c0392b;");
  wheelForm_ = new WheelDataForm;
  wheelError_ = new QLabel;
  wheelError_->setObjectName("wheelError");
  wheelError_->setWordWrap(true);
  wheelError_->setStyleSheet("color: #c0392b;");
  captureInfo_ = new QLabel;
  captureInfo_->setObjectName("captureInfo");
  captureInfo_->setWordWrap(true);
  discardBtn_ = new QPushButton("Discard capture...");
  discardBtn_->setObjectName("discardButton");

  auto* propsTab = new QWidget;
  auto* form = new QFormLayout;
  form->addRow("Name:", name_);
  form->addRow("", nameError_);
  auto* wheelBox = new QGroupBox("Wheel data");
  auto* wheelLay = new QVBoxLayout(wheelBox);
  wheelLay->addWidget(wheelForm_);
  wheelLay->addWidget(wheelError_);
  auto* propsLay = new QVBoxLayout(propsTab);
  propsLay->addLayout(form);
  propsLay->addWidget(wheelBox);
  propsLay->addWidget(captureInfo_);
  propsLay->addWidget(discardBtn_, 0, Qt::AlignLeft);
  propsLay->addStretch(1);

  // ---- Capture tab ----
  sensorCombo_ = new QComboBox;
  sensorCombo_->setObjectName("sensorCombo");
  connDot_ = dotLabel();
  connDot_->setObjectName("connectedDot");
  calDot_ = dotLabel();
  calDot_->setObjectName("calibratedDot");
  auto* connRow = new QHBoxLayout;
  connRow->addWidget(connDot_);
  connRow->addWidget(new QLabel("Connected"));
  connRow->addSpacing(18);
  connRow->addWidget(calDot_);
  connRow->addWidget(new QLabel("Calibrated"));
  connRow->addStretch(1);
  hint_ = new QLabel;
  hint_->setObjectName("captureHint");
  hint_->setWordWrap(true);
  captureBtn_ = new QPushButton("Capture");
  captureBtn_->setProperty("primary", true);   // see Theme.h
  captureBtn_->setObjectName("captureButton");
  saveBtn_ = new QPushButton("Save Model");
  saveBtn_->setProperty("primary", true);   // see Theme.h
  saveBtn_->setObjectName("saveModelButton");
  view_ = new CloudView;

  auto* capTab = new QWidget;
  capturedSensor_ = new QLabel;
  capturedSensor_->setObjectName("capturedSensor");
  capForm_ = new QFormLayout;
  capForm_->addRow("Sensor:", sensorCombo_);        // row 0: choose (model not valid yet)
  capForm_->addRow("Needs:", connRow);              // row 1
  capForm_->addRow("Captured with:", capturedSensor_);   // row 2: fixed (model is valid)
  auto* buttons = new QHBoxLayout;
  buttons->addWidget(captureBtn_);
  buttons->addWidget(saveBtn_);
  buttons->addStretch(1);
  auto* capLay = new QVBoxLayout(capTab);
  capLay->addLayout(capForm_);
  capLay->addWidget(hint_);
  capLay->addLayout(buttons);
  capLay->addWidget(view_, 1);

  tabs_ = new QTabWidget;
  tabs_->addTab(propsTab, "Properties");
  tabs_->addTab(capTab, "Capture");

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  lay->addWidget(tabs_, 1);

  connect(back, &QPushButton::clicked, this, &ModelDetailPage::backRequested);
  connect(name_, &QLineEdit::textEdited, this, &ModelDetailPage::onNameEdited);
  connect(name_, &QLineEdit::editingFinished, this, &ModelDetailPage::onNameFinished);
  connect(wheelForm_, &WheelDataForm::changed, this, &ModelDetailPage::onWheelEdited);
  connect(sensorCombo_, &QComboBox::activated, this, &ModelDetailPage::onSensorSelected);
  connect(captureBtn_, &QPushButton::clicked, this, &ModelDetailPage::onCapture);
  connect(saveBtn_, &QPushButton::clicked, this, &ModelDetailPage::onSave);
  connect(discardBtn_, &QPushButton::clicked, this, &ModelDetailPage::onDiscard);
}

void ModelDetailPage::showModel(std::shared_ptr<WheelModel> model) {
  model_ = std::move(model);
  pending_.reset();
  if (!model_) return;
  const QString name = QString::fromStdString(model_->name);
  title_->setText(name);
  {
    QSignalBlocker block(name_);  // loading the stored name is not an edit
    name_->setText(name);
  }
  nameError_->clear();
  wheelError_->clear();
  wheelForm_->setData(model_->wheel);
  rebuildSensorCombo();
  tabs_->setCurrentIndex(0);
  refreshState();
}

void ModelDetailPage::showEvent(QShowEvent* e) {
  QWidget::showEvent(e);
  if (!model_) return;
  rebuildSensorCombo();   // sensors may have been added / renamed / connected / calibrated meanwhile
  refreshState();
}

std::shared_ptr<ISensor> ModelDetailPage::selectedSensor() const {
  const std::string serial = sensorCombo_->currentData().toString().toStdString();
  if (serial.empty()) return nullptr;
  for (const auto& s : sensors_.sensors())
    if (s->serialNumber() == serial) return s;
  return nullptr;
}

void ModelDetailPage::rebuildSensorCombo() {
  QSignalBlocker block(sensorCombo_);
  sensorCombo_->clear();
  sensorCombo_->addItem("Select sensor...", QString());
  int select = 0;
  for (const auto& s : sensors_.sensors()) {
    // Only sensors that can capture right now (connected and calibrated) are offered.
    if (!sensorReadiness(s.get()).ok()) continue;
    sensorCombo_->addItem(QString::fromStdString(s->name()), QString::fromStdString(s->serialNumber()));
    if (model_ && s->serialNumber() == model_->sensorSerial) select = sensorCombo_->count() - 1;
  }
  sensorCombo_->setCurrentIndex(select);
}

void ModelDetailPage::refreshState() {
  if (!model_) return;
  const bool captured = model_->hasCapture();

  wheelForm_->setReadOnly(captured);
  discardBtn_->setVisible(captured);
  // A valid (captured) model keeps the sensor that captured it: no selection any more, just the fact.
  QString by = QString::fromStdString(model_->sensorSerial);
  for (const auto& s : sensors_.sensors())
    if (s->serialNumber() == model_->sensorSerial) by = QString::fromStdString(s->name()) + " (" + by + ")";
  if (by.isEmpty()) by = "-";
  capturedSensor_->setText(by);
  capForm_->setRowVisible(0, !captured);   // sensor drop-down and requirements only while setting the model up
  capForm_->setRowVisible(1, !captured);
  capForm_->setRowVisible(2, captured);
  captureBtn_->setVisible(!captured);
  saveBtn_->setVisible(!captured);
  if (captured) {
    captureInfo_->setText(QString("Captured %1 by %2: %3 points. The model is saved; the wheel data is locked.")
                              .arg(QString::fromStdString(model_->capturedAt), by).arg(model_->pointCount));
  } else {
    captureInfo_->setText("Not captured yet: use the Capture tab.");
  }

  const auto sensor = selectedSensor();
  const SensorReadiness ready = sensorReadiness(sensor.get());
  connDot_->setPixmap(dotPixmap(connectionColor(ready.connected), 14));
  connDot_->setToolTip(ready.connected ? "Connected" : "Not connected");
  const CalibrationLevel level = sensor && sensor->supportsCalibration() ? levelOf(*sensor) : CalibrationLevel::Full;
  calDot_->setPixmap(dotPixmap(sensor ? calibrationColor(level) : calibrationColor(CalibrationLevel::None), 14));
  calDot_->setToolTip(sensor ? (sensor->supportsCalibration() ? calibrationText(level) : QString("No calibration needed")) : "No sensor");

  const bool canCapture = !captured && ready.ok();
  captureBtn_->setEnabled(canCapture);
  saveBtn_->setEnabled(!captured && pending_ && !pending_->empty());
  if (captured) hint_->setText("This model is valid: captured and saved together with its sensor. To capture it again, discard the capture on the Properties tab.");
  else if (!sensor && sensorCombo_->count() == 1)
    hint_->setText("No sensor is connected and calibrated: connect and calibrate one on the Sensor page first.");
  else if (!ready.ok()) hint_->setText(ready.problem);
  else if (pending_) hint_->setText(QString("Captured %1 points: press Save Model to keep this model.").arg(pending_->size()));
  else hint_->setText("Ready: the sensor is connected and calibrated.");
  hint_->setStyleSheet(!captured && !ready.ok() ? "color: #c0392b;" : "");

  if (captured) {
    if (auto c = models_.cloud(model_)) view_->setCloud(c);
    else { view_->clear(); view_->setMessage("The saved cloud file is missing or unreadable"); }
  } else if (pending_) {
    view_->setCloud(pending_);
  } else {
    view_->clear();
    view_->setMessage("Nothing captured yet");
  }
}

// While typing: show why the name would be refused (nothing is applied yet).
void ModelDetailPage::onNameEdited() {
  if (!model_) return;
  nameError_->setText(QString::fromStdString(models_.validateName(name_->text().toStdString(), model_.get())));
}

// Enter / focus lost: apply a valid name, revert an invalid one.
void ModelDetailPage::onNameFinished() {
  if (!model_) return;
  if (models_.rename(model_, name_->text().toStdString()).empty()) {
    const QString name = QString::fromStdString(model_->name);
    name_->setText(name);
    title_->setText(name);
    nameError_->clear();
    emit modelChanged();
  } else {
    name_->setText(QString::fromStdString(model_->name));
    nameError_->clear();
  }
}

void ModelDetailPage::onWheelEdited() {
  if (!model_) return;
  const WheelData d = wheelForm_->data();
  const std::string err = validate(d);
  wheelError_->setText(QString::fromStdString(err));
  if (!err.empty()) return;                                   // invalid combination: not applied
  if (!models_.setWheelData(model_, d).empty()) return;       // locked (captured)
  pending_.reset();                                           // a preview of another wheel would be misleading
  emit modelChanged();
  refreshState();
}

void ModelDetailPage::onSensorSelected() {
  if (!model_) return;
  const auto s = selectedSensor();
  models_.setSensor(model_, s ? s->name() : std::string(), s ? s->serialNumber() : std::string());
  pending_.reset();
  emit modelChanged();
  refreshState();
}

void ModelDetailPage::onCapture() {
  if (!model_ || model_->hasCapture()) return;
  const auto sensor = selectedSensor();
  const SensorReadiness ready = sensorReadiness(sensor.get());
  if (!ready.ok()) { refreshState(); return; }                // state changed since the button was enabled

  sensor->setWheelUnderTest(specOf(model_->wheel));           // a simulated sensor builds this wheel
  CloudPtr cloud = sensor->grabCloud();                       // one frame (fast for the simulation)
  if (!cloud || cloud->empty()) {
    pending_.reset();
    refreshState();
    hint_->setText("The sensor returned no points. Check the wheel position and try again.");
    hint_->setStyleSheet("color: #c0392b;");
    return;
  }
  pending_ = cloud;
  refreshState();
}

void ModelDetailPage::onSave() {
  if (!model_ || !pending_) return;
  const auto sensor = selectedSensor();
  const std::string err = models_.storeCapture(model_, pending_, sensor ? sensor->name() : std::string(),
                                               sensor ? sensor->serialNumber() : std::string());
  if (!err.empty()) {
    QMessageBox::warning(this, "Save Model", QString::fromStdString(err));
    return;
  }
  pending_.reset();
  emit modelChanged();     // -> Model.json
  refreshState();
}

void ModelDetailPage::onDiscard() {
  if (!model_ || !model_->hasCapture()) return;
  QString text = "Discard the captured 3D model of '" + QString::fromStdString(model_->name) + "'?\nThe point cloud is deleted; you can capture it again.";
  const auto users = apps_.usersOf(AppRef::ZeroMeasurement, model_->id);
  if (!users.empty()) {
    QStringList names;
    for (const auto& a : users) names << QString::fromStdString(a->name);
    text += "\n\nUsed as ZeroMeasurement by: " + names.join(", ") + " (they will lose it).";
  }
  if (QMessageBox::question(this, "Discard capture", text) != QMessageBox::Yes) return;
  apps_.clearReference(AppRef::ZeroMeasurement, model_->id);
  models_.discardCapture(model_);
  pending_.reset();
  emit modelChanged();
  refreshState();
}

}  // namespace wm
