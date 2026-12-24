#include "GUI/MainWindow.h"

#include <QDateTime>
#include <QLabel>
#include <QSplitter>
#include <QListWidget>
#include <QStatusBar>
#include <QStackedWidget>
#include <QTimer>

#include "GUI/AppTab.h"
#include "GUI/CommunicationTab.h"
#include "GUI/LiveViewTab.h"
#include "GUI/ModelTab.h"
#include "GUI/PlcSimulatorProcess.h"
#include "GUI/ResultTab.h"
#include "GUI/SensorTab.h"
#include "GUI/SettingsTab.h"
#include "GUI/WorkflowRunner.h"

namespace wm {

MainWindow::MainWindow(const QString& configDir, const QString& plcSimulator, QWidget* parent)
    : QMainWindow(parent),
      store_(configDir.toStdString()),
      binding_(store_, manager_, commManager_, modelManager_, appManager_) {

  // Restore before the tabs are built, so they show the saved sensors and interfaces right away.
  const auto problems = binding_.restore();

  sensorTab_ = new SensorTab(manager_);
  workflow_ = new WorkflowRunner(commManager_, appManager_, modelManager_, manager_, this);
  liveTab_ = new LiveViewTab(manager_, commManager_, *workflow_);
  commTab_ = new CommunicationTab(commManager_, workflow_);
  modelTab_ = new ModelTab(modelManager_, manager_, appManager_);
  appTab_ = new AppTab(appManager_, modelManager_, manager_, commManager_);

  resultTab_ = new ResultTab(*workflow_);
  simulator_ = new PlcSimulatorProcess(plcSimulator, this);
  settingsTab_ = new SettingsTab(binding_.settings(), *simulator_);

  pages_ = new QStackedWidget;
  pages_->addWidget(liveTab_);
  pages_->addWidget(sensorTab_);
  pages_->addWidget(commTab_);
  pages_->addWidget(modelTab_);
  pages_->addWidget(appTab_);
  pages_->addWidget(resultTab_);
  pages_->addWidget(settingsTab_);

  nav_ = new QListWidget;
  nav_->setObjectName("navigation");
  nav_->addItems({"Live View", "Sensor", "Communication Interface", "Model", "App", "Result", "Settings"});
  nav_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
  nav_->setMinimumWidth(80);
  nav_->setStyleSheet("QListWidget { font-size: 15px; } QListWidget::item { padding: 14px 10px; }");

  // Draggable separator between the sidebar and the page.
  splitter_ = new QSplitter(Qt::Horizontal);
  splitter_->setObjectName("mainSplitter");
  splitter_->setChildrenCollapsible(false);
  splitter_->setHandleWidth(6);
  splitter_->addWidget(nav_);
  splitter_->addWidget(pages_);
  splitter_->setStretchFactor(0, 0);  // the page takes extra space when the window grows
  splitter_->setStretchFactor(1, 1);
  const int navWidth = nav_->sizeHintForColumn(0) + 40;  // initially wide enough for the longest entry
  splitter_->setSizes({navWidth, 1100 - navWidth});
  setCentralWidget(splitter_);

  connect(sensorTab_, &SensorTab::sensorsChanged, liveTab_, &LiveViewTab::refresh);
  connect(sensorTab_, &SensorTab::sensorsChanged, this, &MainWindow::persist);
  connect(commTab_, &CommunicationTab::interfacesChanged, this, &MainWindow::persist);

  // Models and Apps refer to sensors / interfaces / models: keep them in step.
  connect(sensorTab_, &SensorTab::sensorsChanged, modelTab_, &ModelTab::refresh);          // sensor names in the model list
  connect(sensorTab_, &SensorTab::sensorsChanged, appTab_, &AppTab::onSensorsChanged);     // renamed / removed sensors
  connect(commTab_, &CommunicationTab::interfacesChanged, appTab_, &AppTab::onInterfacesChanged);
  connect(commTab_, &CommunicationTab::interfacesChanged, liveTab_, &LiveViewTab::refresh);
  connect(commTab_, &CommunicationTab::interfacesChanged, workflow_, &WorkflowRunner::poll);   // connected / removed: react now
  connect(workflow_, &WorkflowRunner::connectionLost, commTab_, &CommunicationTab::onConnectionLost);
  connect(workflow_, &WorkflowRunner::updated, appTab_, &AppTab::onWorkflowUpdated);         // Reset empties the preview
  connect(modelTab_, &ModelTab::modelsChanged, this, &MainWindow::persist);
  connect(modelTab_, &ModelTab::modelsChanged, appTab_, &AppTab::refresh);                  // a model was removed / discarded
  connect(appTab_, &AppTab::appsChanged, this, &MainWindow::persist);
  connect(settingsTab_, &SettingsTab::settingsChanged, this, &MainWindow::persist);
  connect(nav_, &QListWidget::currentRowChanged, this, [this](int row) {
    pages_->setCurrentIndex(row);
    // Window headline follows the selected page.
    static const char* const kTitles[] = {"Live View", "Sensor Setup", "Communication Interface Setup", "Model Setup", "App Setup", "Result", "Settings"};
    setWindowTitle(QString("Automatic Wheel Mounting - ") + kTitles[row]);
  });
  nav_->setCurrentRow(0);

  // Permanent: messages of the status bar never cover it.
  clock_ = new QLabel;
  clock_->setObjectName("clock");
  clock_->setStyleSheet("font-size: 15px; padding: 2px 8px;");
  statusBar()->addPermanentWidget(clock_);
  updateClock();

  resize(1100, 650);

  if (binding_.settings().startWithPlcSimulator) simulator_->start();

  if (!problems.empty()) {
    QString text;
    for (const auto& p : problems) text += QString::fromStdString(p) + "\n";
    statusBar()->showMessage("Configuration problems: " + text.trimmed());
  }
}

void MainWindow::updateClock() {
  const QDateTime now = QDateTime::currentDateTime();
  clock_->setText(now.toString("yyyy-MM-dd  HH:mm:ss"));
  QTimer::singleShot(1000 - now.time().msec(), Qt::PreciseTimer, this, &MainWindow::updateClock);
}

void MainWindow::persist() {
  const std::string err = binding_.save();
  if (err.empty()) statusBar()->showMessage("Configuration saved", 3000);
  else statusBar()->showMessage("Could not save configuration: " + QString::fromStdString(err));
}

}  // namespace wm
