#pragma once
#include <QWidget>
#include <map>
#include <memory>

#include "Communication/ICommInterface.h"
#include "Sensor/ISensor.h"

class QLabel;
class QVBoxLayout;

namespace wm {

class CloudView;
class CommInterfaceManager;
class SensorManager;
class WorkflowRunner;

/// "Live View" page: what is going on right now. Tiles with the connected sensors, the connected communication
/// interfaces, the number of runs since the application was started and the live state of each PLC / robot; below them the scan, which only appears once the PLC / robot
/// has triggered one and disappears when the next job starts (Reset, Ready, Prepare).
class LiveViewTab : public QWidget {
  Q_OBJECT
 public:
  LiveViewTab(SensorManager& sensors, CommInterfaceManager& interfaces, WorkflowRunner& runner, QWidget* parent = nullptr);

 public slots:
  void refresh();   ///< call when sensors or interfaces changed; follows the workflow by itself

 protected:
  void showEvent(QShowEvent* e) override;

 private:
  void refreshStatus();
  void refreshScan();
  QWidget* statusOf(const std::shared_ptr<ICommInterface>& item);

  SensorManager& sensors_;
  CommInterfaceManager& interfaces_;
  WorkflowRunner& runner_;
  QLabel *sensorsTitle_, *sensorsText_, *interfacesTitle_, *interfacesText_, *scanTitle_, *runs_, *runsDetail_;
  QVBoxLayout* statusLay_;
  QWidget* statusList_ = nullptr;   // rebuilt on every change
  CloudView* view_;
  std::map<const ICommInterface*, CloudPtr> scans_;   // last scan seen per interface
  CloudPtr shown_;
};

}  // namespace wm
