#pragma once
#include <QString>
#include <QWidget>

class QListWidget;
class QStackedWidget;

namespace wm {

class CommInterfaceManager;
class CommunicationDetailPage;
class WorkflowRunner;

/// "Communication Interface" page: add KUKA / ABB / 64-bit PLC interfaces, shown as tiles
/// (picture + name + trash icon); clicking a tile opens its detail page.
class CommunicationTab : public QWidget {
  Q_OBJECT
 public:
  explicit CommunicationTab(CommInterfaceManager& manager, WorkflowRunner* runner = nullptr, QWidget* parent = nullptr);

 public slots:
  void onConnectionLost();   ///< a connection ended by itself: show it

 signals:
  void interfacesChanged();

 private:
  void onAddClicked();
  void confirmDelete(const QString& name);
  void refresh();
  void showDetail(const QString& name);
  void showOverview();

  CommInterfaceManager& manager_;
  QStackedWidget* pages_;  // 0 = overview (tiles), 1 = detail
  QListWidget* tiles_;
  CommunicationDetailPage* detail_;
};

}  // namespace wm
