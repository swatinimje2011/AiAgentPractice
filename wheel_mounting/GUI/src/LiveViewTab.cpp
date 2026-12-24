#include "GUI/LiveViewTab.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QTime>
#include <QVBoxLayout>

#include "GUI/CloudView.h"
#include "GUI/SensorImages.h"   // connectionColor
#include "GUI/Theme.h"
#include "GUI/WorkflowRunner.h"
#include "Sensor/SensorManager.h"

namespace wm {

namespace {
const char* const kStateNames[] = {"Reset", "Ready", "Prepare", "Scan", "Process", "Done"};

QFrame* makeTile(const char* name, QLabel*& title, QVBoxLayout*& lay) {
  auto* f = new QFrame;
  f->setObjectName(name);
  f->setStyleSheet(QString("QFrame#%1 { background: %2; border: 1px solid %3; border-top: 3px solid %4; border-radius: 8px; }")
                       .arg(name, theme::kCard, theme::kBorder, theme::kAccent));
  title = new QLabel;
  title->setStyleSheet(QString("font-size: 14px; font-weight: bold; color: %1;").arg(theme::kNavy));
  lay = new QVBoxLayout(f);
  lay->addWidget(title);
  return f;
}
QString dotLine(const QString& text) {
  return "<span style='color:" + connectionColor(true).name() + ";'>&#9679;</span> " + text;
}
QString none(const QString& text) { return "<span style='color:#7f8c8d;'>" + text + "</span>"; }
}  // namespace

LiveViewTab::LiveViewTab(SensorManager& sensors, CommInterfaceManager& interfaces, WorkflowRunner& runner, QWidget* parent)
    : QWidget(parent), sensors_(sensors), interfaces_(interfaces), runner_(runner) {
  QVBoxLayout *sensorsLay, *interfacesLay;
  QLabel* statusTitle;
  auto* sensorsTile = makeTile("sensorsTile", sensorsTitle_, sensorsLay);
  auto* interfacesTile = makeTile("interfacesTile", interfacesTitle_, interfacesLay);
  auto* statusTile = makeTile("statusTile", statusTitle, statusLay_);
  statusTitle->setText("Live Status");
  sensorsText_ = new QLabel;
  sensorsText_->setObjectName("connectedSensors");
  sensorsLay->addWidget(sensorsText_);
  sensorsLay->addStretch(1);
  interfacesText_ = new QLabel;
  interfacesText_->setObjectName("connectedInterfaces");
  interfacesLay->addWidget(interfacesText_);
  interfacesLay->addStretch(1);

  QVBoxLayout* runsLay;
  QLabel* runsTitle;
  auto* runsTile = makeTile("runsTile", runsTitle, runsLay);
  runsTitle->setText("Run Counter");
  runsTile->setToolTip("Runs since the application was started.\nOK: Done with a result. Failed: Prepare, Scan or Process ended with an error.");
  runs_ = new QLabel;
  runs_->setObjectName("runCounter");
  runs_->setStyleSheet("font-size: 28px; font-weight: bold;");
  runsDetail_ = new QLabel;
  runsDetail_->setObjectName("runDetail");
  runsLay->addWidget(runs_);
  runsLay->addWidget(runsDetail_);
  runsLay->addStretch(1);

  auto* tiles = new QHBoxLayout;
  tiles->addWidget(sensorsTile, 1);
  tiles->addWidget(interfacesTile, 1);
  tiles->addWidget(runsTile);
  tiles->addWidget(statusTile, 2);

  scanTitle_ = new QLabel;
  scanTitle_->setObjectName("scanTitle");
  view_ = new CloudView;
  view_->setMinimumHeight(240);
  auto* lay = new QVBoxLayout(this);
  lay->addLayout(tiles);
  lay->addWidget(scanTitle_);
  lay->addWidget(view_, 1);

  connect(&runner_, &WorkflowRunner::updated, this, &LiveViewTab::refresh);
  refresh();
}

void LiveViewTab::showEvent(QShowEvent* e) {
  QWidget::showEvent(e);
  refresh();
}

void LiveViewTab::refresh() {
  QStringList lines;
  for (const auto& s : sensors_.connectedSensors())
    lines << dotLine(QString::fromStdString(s->name()).toHtmlEscaped() + QString(" (ID %1)").arg(s->sensorId()));
  sensorsTitle_->setText(QString("Connected Sensors (%1)").arg(lines.size()));
  sensorsText_->setText(lines.isEmpty() ? none("No sensor connected") : lines.join("<br>"));

  lines.clear();
  for (const auto& i : interfaces_.interfaces())
    if (i->isConnected())
      lines << dotLine(QString::fromStdString(i->name()).toHtmlEscaped() +
                       QString(" (%1:%2)").arg(QString::fromStdString(i->host())).arg(i->port()));
  interfacesTitle_->setText(QString("Connected Com Interfaces (%1)").arg(lines.size()));
  interfacesText_->setText(lines.isEmpty() ? none("No communication interface connected") : lines.join("<br>"));

  runs_->setText(QString::number(runner_.runsOk() + runner_.runsFailed()));
  runsDetail_->setText(QString("<span style='color:#1e8449;'>OK: %1</span> &nbsp; <span style='color:#c0392b;'>Failed: %2</span>")
                           .arg(runner_.runsOk()).arg(runner_.runsFailed()));

  refreshStatus();
  refreshScan();
}

void LiveViewTab::refreshStatus() {
  delete statusList_;
  statusList_ = new QWidget;
  auto* lay = new QVBoxLayout(statusList_);
  lay->setContentsMargins(0, 0, 0, 0);
  bool any = false;
  for (const auto& i : interfaces_.interfaces()) {
    if (!i->isConnected() && i->linkError().empty()) continue;   // simply not in use
    lay->addWidget(statusOf(i));
    any = true;
  }
  if (!any) lay->addWidget(new QLabel(none("Waiting for a PLC / robot: connect one on the Communication Interface page")));
  lay->addStretch(1);
  statusLay_->addWidget(statusList_);
}

QWidget* LiveViewTab::statusOf(const std::shared_ptr<ICommInterface>& item) {
  const bool on = item->isConnected();
  const auto& c = runner_.controller(item);
  const PlcTelegram out = decode(item->output());

  auto* w = new QWidget;
  auto* lay = new QVBoxLayout(w);
  lay->setContentsMargins(0, 0, 0, 0);
  auto* head = new QLabel;
  head->setObjectName("liveState");
  head->setTextFormat(Qt::PlainText);
  head->setText(QString::fromStdString(item->name()) + ": " +
                (on ? QString(phaseText(c.phase())) + (c.appName().empty() ? "" : " - App '" + QString::fromStdString(c.appName()) + "'")
                    : QString("Not connected")));
  lay->addWidget(head);
  if (on) {
    auto* row = new QHBoxLayout;
    for (int i = 0; i < 6; ++i) {
      auto* l = new QLabel(kStateNames[i]);
      const bool set = out.state & (1 << i);
      l->setObjectName(QString("live") + kStateNames[i]);
      l->setProperty("active", set);
      l->setAlignment(Qt::AlignCenter);
      l->setStyleSheet(set ? "background: #27ae60; color: white; border-radius: 4px; padding: 4px;"
                           : "background: #d5d8dc; color: #566573; border-radius: 4px; padding: 4px;");
      row->addWidget(l);
    }
    lay->addLayout(row);
  }
  if (const QString problem = runner_.problem(item); !problem.isEmpty()) {
    auto* l = new QLabel(problem);
    l->setObjectName("liveError");
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    l->setStyleSheet("color: #c0392b;");
    lay->addWidget(l);
  }
  if (on && (out.state & kDone)) {
    auto* l = new QLabel(QString::fromUtf8("X %1  Y %2  Z %3 mm   Yaw %4  Pitch %5  Roll %6 °")
                             .arg(out.pose.xMm, 0, 'f', 1).arg(out.pose.yMm, 0, 'f', 1).arg(out.pose.zMm, 0, 'f', 1)
                             .arg(out.pose.yawDeg, 0, 'f', 2).arg(out.pose.pitchDeg, 0, 'f', 2).arg(out.pose.rollDeg, 0, 'f', 2));
    l->setObjectName("liveResult");
    l->setStyleSheet("font-weight: bold;");
    lay->addWidget(l);
  }
  return w;
}

void LiveViewTab::refreshScan() {
  // The newest scan of any interface; gone as soon as the job it belongs to is gone.
  CloudPtr fresh;
  std::string from;
  bool stillThere = false, connected = false;
  std::map<const ICommInterface*, CloudPtr> now;
  for (const auto& i : interfaces_.interfaces()) {
    connected = connected || i->isConnected();
    const auto& c = runner_.controller(i);
    const CloudPtr scan = c.lastScan();
    if (!scan) continue;
    now[i.get()] = scan;
    if (scan == shown_) stillThere = true;
    const auto old = scans_.find(i.get());
    if (old == scans_.end() || old->second != scan) {
      fresh = scan;
      from = "Scan of App '" + c.appName() + "' (" + i->name() + ")";
    }
  }
  scans_ = std::move(now);
  if (fresh) {
    shown_ = fresh;
    view_->setCloud(fresh);
    scanTitle_->setText(QString::fromStdString(from) + QTime::currentTime().toString(", HH:mm:ss"));
  } else if (!stillThere) {
    shown_.reset();
    view_->clear();
    scanTitle_->setText("No scan yet");
  }
  view_->setMessage(connected ? "Waiting for a scan from the PLC / robot" : "No PLC / robot connected");
}

}  // namespace wm
