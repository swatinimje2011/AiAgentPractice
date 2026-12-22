#include "GUI/AddAppDialog.h"

#include <QDialogButtonBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "Application/ApplicationManager.h"

namespace wm {

AddAppDialog::AddAppDialog(const ApplicationManager& manager, QWidget* parent) : QDialog(parent), manager_(manager) {
  setWindowTitle("Add App");
  setMinimumWidth(380);
  name_ = new QLineEdit(QString::fromStdString(manager.suggestName()));
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(ApplicationManager::kMaxNameLength));
  name_->selectAll();
  error_ = new QLabel;
  error_->setObjectName("errorLabel");
  error_->setStyleSheet("color: #c0392b;");
  buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(new QLabel("App name (e.g. Mount_FrontLeft):"));
  lay->addWidget(name_);
  lay->addWidget(error_);
  lay->addWidget(buttons_);
  connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(name_, &QLineEdit::textChanged, this, &AddAppDialog::validate);
  validate();
}

void AddAppDialog::validate() {
  const std::string err = manager_.validateName(name_->text().toStdString());
  error_->setText(name_->text().trimmed().isEmpty() ? QString() : QString::fromStdString(err));   // no nagging before typing
  buttons_->button(QDialogButtonBox::Ok)->setEnabled(err.empty());
}

QString AddAppDialog::appName() const { return name_->text().trimmed(); }

}  // namespace wm
