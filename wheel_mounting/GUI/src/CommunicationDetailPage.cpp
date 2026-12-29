#include "GUI/CommunicationDetailPage.h"

#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QTabWidget>
#include <QVBoxLayout>

#include "Communication/CommInterfaceManager.h"
#include "GUI/WorkflowWidget.h"

namespace wm {

CommunicationDetailPage::CommunicationDetailPage(CommInterfaceManager& manager, WorkflowRunner* runner, QWidget* parent)
    : QWidget(parent), manager_(manager) {
  auto* back = new QPushButton("< Back to interfaces");
  title_ = new QLabel;
  title_->setStyleSheet("font-size: 18px; font-weight: bold;");
  auto* top = new QHBoxLayout;
  top->addWidget(back);
  top->addWidget(title_, 1);

  name_ = new QLineEdit;
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(CommInterfaceManager::kMaxNameLength));
  nameError_ = new QLabel;
  nameError_->setObjectName("nameError");
  nameError_->setStyleSheet("color: #c0392b;");
  type_ = new QLabel;
  description_ = new QLabel;
  description_->setWordWrap(true);
  status_ = new QLabel;
  toggleBtn_ = new QPushButton;
  toggleBtn_->setProperty("primary", true);   // see Theme.h
  toggleBtn_->setObjectName("toggleConnectionButton");
  toggleBtn_->setMinimumHeight(34);
  port_ = new QSpinBox;
  port_->setObjectName("portSpinBox");
  port_->setRange(1, 65535);

  host_ = new QLineEdit;
  host_->setObjectName("hostEdit");
  host_->setToolTip("IPv4 address of the PLC / robot. 127.0.0.1 = this computer (PLC Simulator)");

  auto* box = new QGroupBox("Overview");
  auto* form = new QFormLayout(box);
  form->addRow("Name:", name_);
  form->addRow("", nameError_);
  form->addRow("Type:", type_);
  form->addRow("Description:", description_);
  form->addRow("Status:", status_);
  form->addRow("IP address:", host_);
  form->addRow("Port:", port_);

  auto* lay = new QVBoxLayout(this);
  lay->addLayout(top);
  auto* properties = new QWidget;
  auto* propsLay = new QVBoxLayout(properties);
  propsLay->addWidget(box);
  propsLay->addWidget(toggleBtn_);
  propsLay->addStretch(1);
  tabs_ = new QTabWidget;
  tabs_->addTab(properties, "Properties");
  if (runner) {
    workflow_ = new WorkflowWidget(*runner);
    tabs_->addTab(workflow_, "Workflow");
  }
  lay->addWidget(tabs_, 1);

  connect(back, &QPushButton::clicked, this, &CommunicationDetailPage::backRequested);
  connect(toggleBtn_, &QPushButton::clicked, this, &CommunicationDetailPage::onToggleConnection);
  connect(name_, &QLineEdit::textEdited, this, &CommunicationDetailPage::onNameEdited);
  connect(name_, &QLineEdit::editingFinished, this, &CommunicationDetailPage::onNameFinished);
  connect(host_, &QLineEdit::editingFinished, this, &CommunicationDetailPage::onHostFinished);
  connect(port_, &QSpinBox::valueChanged, this, [this](int v) {
    if (!item_) return;
    item_->setPort(v);
    emit portChanged();
  });
}

void CommunicationDetailPage::showInterface(std::shared_ptr<ICommInterface> item) {
  item_ = std::move(item);
  if (!item_) return;
  const QString name = QString::fromStdString(item_->name());
  title_->setText(name);
  QSignalBlocker blockName(name_);
  name_->setText(name);
  nameError_->clear();
  type_->setText(QString::fromStdString(item_->displayName()));
  description_->setText(QString::fromStdString(item_->description()));
  {
    QSignalBlocker block(port_);  // loading the stored value is not an edit
    port_->setValue(item_->port());
  }
  host_->setText(QString::fromStdString(item_->host()));
  if (workflow_) workflow_->setInterface(item_);
  updateState();
}

void CommunicationDetailPage::updateState() {
  const bool on = item_ && item_->isConnected();
  status_->setText(on ? "<span style='color:#27ae60;'>&#9679; Connected</span>"
                      : "<span style='color:#dc3545;'>&#9679; Disconnected</span>");
  toggleBtn_->setText(on ? "Disconnect" : "Connect");
  port_->setEnabled(!on);  // the port of a live connection can't be changed
  host_->setEnabled(!on);
  if (item_ && !item_->linkError().empty())
    status_->setText(status_->text() + " - " + QString::fromStdString(item_->linkError()).toHtmlEscaped());
  port_->setToolTip(on ? "Disconnect to change the port" : QString());
}

void CommunicationDetailPage::onToggleConnection() {
  if (!item_) return;
  if (item_->isConnected()) {
    item_->disconnect();
  } else if (!item_->connect()) {
    QMessageBox::warning(this, "Connect", "Could not connect to " + QString::fromStdString(item_->name()) + ".\n" +
                                              QString::fromStdString(item_->linkError()) +
                                              ".\n\nStart the PLC / robot (or the PLC Simulator) first and check IP address and port.");
  }
  updateState();
  emit connectionChanged();
}

// Enter / focus lost: apply a valid address, revert an invalid one.
void CommunicationDetailPage::onHostFinished() {
  if (!item_) return;
  const std::string before = item_->host();
  item_->setHost(host_->text().trimmed().toStdString());
  host_->setText(QString::fromStdString(item_->host()));
  if (item_->host() != before) emit portChanged();
}

// While typing: show why the name would be refused (nothing is applied yet).
void CommunicationDetailPage::onNameEdited() {
  if (!item_) return;
  nameError_->setText(QString::fromStdString(manager_.validateName(name_->text().toStdString(), item_.get())));
}

// Enter / focus lost: apply a valid name, revert an invalid one.
void CommunicationDetailPage::onNameFinished() {
  if (!item_) return;
  const std::string typed = name_->text().toStdString();
  if (manager_.rename(item_, typed).empty()) {
    const QString name = QString::fromStdString(item_->name());
    name_->setText(name);  // shows the trimmed name
    title_->setText(name);
    nameError_->clear();
    emit renamed();
  } else {
    name_->setText(QString::fromStdString(item_->name()));  // revert
    nameError_->clear();
  }
}

}  // namespace wm
