#include "GUI/CalibrationWidget.h"

#include <QDateTime>
#include <QEvent>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSplitter>
#include <QVBoxLayout>

#include "Calibration/CalibrationSession.h"
#include "GUI/Theme.h"

namespace wm {

namespace {
QPushButton* button(const QString& text, const QString& objectName) {
  auto* b = new QPushButton(text);
  b->setObjectName(objectName);
  return b;
}
}  // namespace

CalibrationWidget::CalibrationWidget(QWidget* parent) : QWidget(parent) {
  hint_ = new QLabel;
  hint_->setObjectName("calibrationHint");
  hint_->setWordWrap(true);

  // ---- step 1 ----
  auto* step1 = new QGroupBox("Step 1 - Camera calibration");
  captureViewBtn_ = button("Capture view", "captureViewButton");
  captureViewBtn_->setToolTip("Show the calibration plate to the cameras in a new position");
  calibrateCameraBtn_ = button("Calibrate camera", "calibrateCameraButton");
  clearViewsBtn_ = button("Clear", "clearViewsButton");
  viewCount_ = new QLabel;
  viewCount_->setObjectName("viewCount");
  viewCount_->setWordWrap(true);
  cameraResult_ = new QLabel;
  cameraResult_->setObjectName("cameraResult");
  cameraResult_->setTextFormat(Qt::RichText);
  cameraResult_->setWordWrap(true);
  auto* row1 = new QHBoxLayout;
  row1->addWidget(captureViewBtn_);
  row1->addWidget(calibrateCameraBtn_);
  row1->addWidget(clearViewsBtn_);
  auto* l1 = new QVBoxLayout(step1);
  l1->addLayout(row1);
  l1->addWidget(viewCount_);
  l1->addWidget(cameraResult_);

  // ---- step 2 ----
  auto* step2 = new QGroupBox("Step 2 - Hand-eye calibration (sensor on the robot flange)");
  capturePoseBtn_ = button("Move robot && capture", "capturePoseButton");
  capturePoseBtn_->setToolTip("The simulated robot moves the flange to a new pose and the camera captures the plate");
  calibrateHandEyeBtn_ = button("Calibrate hand-eye", "calibrateHandEyeButton");
  clearPosesBtn_ = button("Clear", "clearPosesButton");
  poseCount_ = new QLabel;
  poseCount_->setObjectName("poseCount");
  poseCount_->setWordWrap(true);
  handEyeResult_ = new QLabel;
  handEyeResult_->setObjectName("handEyeResult");
  handEyeResult_->setTextFormat(Qt::RichText);
  handEyeResult_->setWordWrap(true);
  auto* row2 = new QHBoxLayout;
  row2->addWidget(capturePoseBtn_);
  row2->addWidget(calibrateHandEyeBtn_);
  row2->addWidget(clearPosesBtn_);
  auto* l2 = new QVBoxLayout(step2);
  l2->addLayout(row2);
  l2->addWidget(poseCount_);
  l2->addWidget(handEyeResult_);

  log_ = new QPlainTextEdit;
  log_->setObjectName("calibrationLog");
  log_->setReadOnly(true);
  log_->setMaximumBlockCount(200);
  log_->setMinimumHeight(90);
  log_->setMaximumHeight(110);

  recalibrateBtn_ = button("Recalibrate", "recalibrateButton");
  recalibrateBtn_->setToolTip("Discard the current calibration of this sensor and start again from step 1");
  auto* header = new QHBoxLayout;
  header->addWidget(hint_, 1);
  header->addWidget(recalibrateBtn_);

  auto* left = new QVBoxLayout;
  left->addLayout(header);
  left->addWidget(step1);
  left->addWidget(step2);
  left->addWidget(log_);
  left->addStretch(1);
  auto* leftW = new QWidget;
  leftW->setLayout(left);
  auto* scroll = new QScrollArea;   // the controls scroll on small windows instead of being squeezed
  scroll->setWidget(leftW);
  scroll->setWidgetResizable(true);
  scroll->setFrameShape(QFrame::NoFrame);

  image_ = new QLabel("Simulated camera image\n(appears when you capture)");
  image_->setObjectName("calibrationImage");
  image_->setAlignment(Qt::AlignCenter);
  image_->setMinimumSize(320, 256);
  image_->installEventFilter(this);   // the picture follows the size of its area
  image_->setStyleSheet(QString("background: %1; color: #999;").arg(theme::kViewDark));

  auto* split = new QSplitter(Qt::Horizontal);   // draggable separator between controls and image
  split->setObjectName("calibrationSplitter");
  split->setChildrenCollapsible(false);
  split->setHandleWidth(6);
  split->addWidget(scroll);
  split->addWidget(image_);
  split->setStretchFactor(0, 0);   // the image takes extra space when the window grows
  split->setStretchFactor(1, 1);
  auto* lay = new QHBoxLayout(this);
  lay->addWidget(split);

  connect(captureViewBtn_, &QPushButton::clicked, this, &CalibrationWidget::captureView);
  connect(calibrateCameraBtn_, &QPushButton::clicked, this, &CalibrationWidget::calibrateCamera);
  connect(clearViewsBtn_, &QPushButton::clicked, this, &CalibrationWidget::clearViews);
  connect(capturePoseBtn_, &QPushButton::clicked, this, &CalibrationWidget::captureRobotPose);
  connect(calibrateHandEyeBtn_, &QPushButton::clicked, this, &CalibrationWidget::calibrateHandEye);
  connect(clearPosesBtn_, &QPushButton::clicked, this, &CalibrationWidget::clearPoses);
  connect(recalibrateBtn_, &QPushButton::clicked, this, &CalibrationWidget::recalibrate);
  updateButtons();
  const int needed = leftW->minimumSizeHint().width() + scroll->verticalScrollBar()->sizeHint().width();
  scroll->setMinimumWidth(needed);   // never so narrow that buttons are cut off
  split->setSizes({qMax(needed, 480), 700});
}

CalibrationWidget::~CalibrationWidget() = default;

CalibrationSession& CalibrationWidget::session() { return *sessions_.at(sensor_.get()).session; }

void CalibrationWidget::setSensor(std::shared_ptr<ISensor> sensor) {
  sensor_ = std::move(sensor);
  log_->clear();
  picture_ = QPixmap();
  image_->setPixmap(QPixmap());
  image_->setText("Simulated camera image\n(appears when you capture)");
  if (sensor_ && !sessions_.count(sensor_.get())) {
    auto s = std::make_shared<CalibrationSession>();
    const std::string saved = sensor_->calibrationJson();
    if (!saved.empty() && s->loadJson(saved)) log("Loaded the saved calibration of this sensor.");
    sessions_[sensor_.get()] = {sensor_, std::move(s)};
  }
  updateButtons();
}

void CalibrationWidget::updateState() { updateButtons(); }

void CalibrationWidget::log(const QString& text) {
  log_->appendPlainText(QDateTime::currentDateTime().toString("hh:mm:ss  ") + text);
}

void CalibrationWidget::showImage(const RgbImage& img) {
  if (img.empty()) return;
  const QImage qi(img.data.data(), img.width, img.height, img.width * 3, QImage::Format_RGB888);
  picture_ = QPixmap::fromImage(qi.copy());
  fitImage();
}

void CalibrationWidget::fitImage() {
  if (!picture_.isNull()) image_->setPixmap(picture_.scaled(image_->size(), Qt::KeepAspectRatio, Qt::SmoothTransformation));
}

bool CalibrationWidget::eventFilter(QObject* o, QEvent* e) {
  if (o == image_ && e->type() == QEvent::Resize) fitImage();
  return QWidget::eventFilter(o, e);
}

void CalibrationWidget::updateButtons() {
  const bool connected = sensor_ && sensor_->isConnected();
  const bool have = sensor_ && sessions_.count(sensor_.get());
  const int views = have ? session().cameraViewCount() : 0;
  const int poses = have ? session().handEyePoseCount() : 0;
  const bool camOk = have && session().camera().valid;

  hint_->setText(connected ? "Simulated calibration plate (9x7 circle grid) and simulated robot."
                           : "<span style='color:#c0392b;'>The sensor is disconnected - connect it on the Properties tab "
                             "to calibrate.</span>");
  captureViewBtn_->setEnabled(connected);
  calibrateCameraBtn_->setEnabled(connected && views >= CalibrationSession::kMinCameraViews);
  clearViewsBtn_->setEnabled(views > 0);
  capturePoseBtn_->setEnabled(connected && camOk);
  capturePoseBtn_->setToolTip(camOk ? "The simulated robot moves the flange to a new pose and the camera captures the plate"
                                    : "Calibrate the camera first (step 1)");
  calibrateHandEyeBtn_->setEnabled(connected && camOk && poses >= CalibrationSession::kMinHandEyePoses);
  clearPosesBtn_->setEnabled(poses > 0);
  recalibrateBtn_->setEnabled(have && (views > 0 || poses > 0 || camOk));  // nothing to discard otherwise

  viewCount_->setText(QString("Views captured: %1   (minimum %2, 15 or more recommended)")
                          .arg(views).arg(CalibrationSession::kMinCameraViews));
  poseCount_->setText(QString("Robot poses captured: %1   (minimum %2, 12 or more recommended)")
                          .arg(poses).arg(CalibrationSession::kMinHandEyePoses));
  showResults();
}

void CalibrationWidget::showResults() {
  const bool have = sensor_ && sessions_.count(sensor_.get());
  if (!have || !session().camera().valid) {
    cameraResult_->setText("<span style='color:#dc3545;'>&#9679; Camera not calibrated</span>");
  } else {
    const auto& c = session().camera();
    cameraResult_->setText(
        QString("<span style='color:#27ae60;'>&#9679; Camera calibrated</span> (%1 views)<br>"
                "Focal length: %2 / %3 px &nbsp; Principal point: %4, %5<br>"
                "Baseline: %6 mm &nbsp; Reprojection error: <b>%7 px</b>")
            .arg(c.views).arg(c.fxL, 0, 'f', 1).arg(c.fyL, 0, 'f', 1).arg(c.cxL, 0, 'f', 1).arg(c.cyL, 0, 'f', 1)
            .arg(c.baseline * 1000, 0, 'f', 2).arg(c.rmsStereo, 0, 'f', 3));
  }

  if (!have || !session().handEye().valid) {
    handEyeResult_->setText("<span style='color:#dc3545;'>&#9679; Hand-eye not calibrated</span>");
  } else {
    const auto& h = session().handEye();
    const auto& m = h.flangeFromCamera;
    QString matrix = "<pre style='margin:2px 0;'>";
    for (int r = 0; r < 4; ++r)
      matrix += QString("[%1 %2 %3 %4]\n").arg(m[r * 4 + 0], 8, 'f', 4).arg(m[r * 4 + 1], 8, 'f', 4)
                                         .arg(m[r * 4 + 2], 8, 'f', 4).arg(m[r * 4 + 3], 8, 'f', 4);
    matrix += "</pre>";
    handEyeResult_->setText(
        QString("<span style='color:#27ae60;'>&#9679; Hand-eye calibrated</span> (%1 poses)<br>"
                "Camera pose in the flange frame (m):%2"
                "Plate position scatter: <b>%3 mm</b> &nbsp; "
                "Error vs. simulation truth: %4 mm, %5&deg;")
            .arg(h.poses).arg(matrix).arg(h.scatterMm, 0, 'f', 2).arg(h.transErrMm, 0, 'f', 2).arg(h.rotErrDeg, 0, 'f', 3));
  }
}

void CalibrationWidget::captureView() {
  if (!sensor_) return;
  const auto r = session().captureCameraView();
  log(QString::fromStdString(r.message));
  showImage(r.image);
  updateButtons();
}

void CalibrationWidget::calibrateCamera() {
  if (!sensor_) return;
  const auto c = session().calibrateCamera();
  log(QString::fromStdString(session().lastMessage()));
  if (c.valid) storeResult();   // also drops any hand-eye data made with the old camera calibration
  updateButtons();
}

void CalibrationWidget::clearViews() {
  if (!sensor_) return;
  session().resetCameraViews();
  log("Captured views cleared");
  updateButtons();
}

void CalibrationWidget::captureRobotPose() {
  if (!sensor_) return;
  const auto r = session().captureRobotPose();
  log(QString::fromStdString(r.message));
  showImage(r.image);
  updateButtons();
}

void CalibrationWidget::calibrateHandEye() {
  if (!sensor_) return;
  const auto h = session().calibrateHandEye();
  log(QString::fromStdString(session().lastMessage()));
  if (h.valid) storeResult();
  updateButtons();
}

void CalibrationWidget::clearPoses() {
  if (!sensor_) return;
  session().resetHandEyePoses();
  log("Captured robot poses cleared");
  updateButtons();
}

void CalibrationWidget::recalibrate() {
  if (!sensor_) return;
  if (session().camera().valid) {  // a saved result will be lost: ask first
    const auto answer = QMessageBox::question(
        this, "Recalibrate",
        "Discard the current calibration of '" + QString::fromStdString(sensor_->name()) +
            "' and start again from step 1?\nThe saved result will be deleted.");
    if (answer != QMessageBox::Yes) return;
  }
  session().resetAll();
  sensor_->setCalibrationJson("");   // the stored result is gone, too
  picture_ = QPixmap();
  image_->setPixmap(QPixmap());
  image_->setText("Simulated camera image\n(appears when you capture)");
  log(QString::fromStdString(session().lastMessage()));
  updateButtons();
  emit calibrationChanged();         // -> saved to Sensor.json
}

void CalibrationWidget::storeResult() {
  sensor_->setCalibrationJson(session().toJson());  // saved to Sensor.json by the main window
  emit calibrationChanged();
}

}  // namespace wm
