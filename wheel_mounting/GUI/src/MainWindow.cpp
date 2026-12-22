#include "GUI/MainWindow.h"

#include <QHBoxLayout>
#include <QListWidget>
#include <QStatusBar>
#include <QStackedWidget>

#include "GUI/CommunicationTab.h"
#include "GUI/LiveViewTab.h"
#include "GUI/SensorTab.h"

namespace wm {

MainWindow::MainWindow(const QString& configDir, QWidget* parent)
    : QMainWindow(parent),
      store_(configDir.toStdString()),
      binding_(store_, manager_, commManager_) {
  setWindowTitle("Automatic Wheel Mounting - Sensor Setup");

  // Restore before the tabs are built, so they show the saved sensors and interfaces right away.
  const auto problems = binding_.restore();

  sensorTab_ = new SensorTab(manager_);
  liveTab_ = new LiveViewTab(manager_);
  commTab_ = new CommunicationTab(commManager_);

  pages_ = new QStackedWidget;
  pages_->addWidget(liveTab_);
  pages_->addWidget(sensorTab_);
  pages_->addWidget(commTab_);

  nav_ = new QListWidget;
  nav_->addItems({"Live View", "Sensor", "Communication Interface"});
  nav_->setFixedWidth(190);
  nav_->setStyleSheet("QListWidget { font-size: 15px; } QListWidget::item { padding: 14px 10px; }");

  auto* central = new QWidget;
  auto* lay = new QHBoxLayout(central);
  lay->addWidget(nav_);
  lay->addWidget(pages_, 1);
  setCentralWidget(central);

  connect(sensorTab_, &SensorTab::sensorsChanged, liveTab_, &LiveViewTab::refresh);
  connect(sensorTab_, &SensorTab::sensorsChanged, this, &MainWindow::persist);
  connect(commTab_, &CommunicationTab::interfacesChanged, this, &MainWindow::persist);
  connect(nav_, &QListWidget::currentRowChanged, this, [this](int row) {
    pages_->setCurrentIndex(row);
    liveTab_->setActive(pages_->widget(row) == liveTab_);  // stream only while visible
  });
  nav_->setCurrentRow(0);

  resize(1100, 650);

  if (!problems.empty()) {
    QString text;
    for (const auto& p : problems) text += QString::fromStdString(p) + "\n";
    statusBar()->showMessage("Configuration problems: " + text.trimmed());
  }
}

void MainWindow::persist() {
  const std::string err = binding_.save();
  if (err.empty()) statusBar()->showMessage("Configuration saved", 3000);
  else statusBar()->showMessage("Could not save configuration: " + QString::fromStdString(err));
}

}  // namespace wm
