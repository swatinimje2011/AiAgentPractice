#include "GUI/MainWindow.h"

#include <QSplitter>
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
  nav_->setObjectName("navigation");
  nav_->addItems({"Live View", "Sensor", "Communication Interface"});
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
  connect(nav_, &QListWidget::currentRowChanged, this, [this](int row) {
    pages_->setCurrentIndex(row);
    // Window headline follows the selected page.
    static const char* const kTitles[] = {"Live View", "Sensor Setup", "Communication Interface Setup"};
    setWindowTitle(QString("Automatic Wheel Mounting - ") + kTitles[row]);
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
