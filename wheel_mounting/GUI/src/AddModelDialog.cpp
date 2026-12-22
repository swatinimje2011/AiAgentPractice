#include "GUI/AddModelDialog.h"

#include <QDialogButtonBox>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QVBoxLayout>

#include "GUI/WheelDataForm.h"
#include "Model/ModelManager.h"

namespace wm {

AddModelDialog::AddModelDialog(const ModelManager& manager, QWidget* parent) : QDialog(parent), manager_(manager) {
  setWindowTitle("Add Model");
  setMinimumWidth(440);

  name_ = new QLineEdit(QString::fromStdString(manager.suggestName()));
  name_->setObjectName("nameEdit");
  name_->setMaxLength(static_cast<int>(ModelManager::kMaxNameLength));
  name_->selectAll();

  form_ = new WheelDataForm;
  auto* wheelBox = new QGroupBox("Wheel data");
  auto* wheelLay = new QVBoxLayout(wheelBox);
  wheelLay->addWidget(form_);

  error_ = new QLabel;
  error_->setObjectName("errorLabel");
  error_->setWordWrap(true);
  error_->setStyleSheet("color: #c0392b;");

  buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(new QLabel("Model name (e.g. Wheel_FrontLeft):"));
  lay->addWidget(name_);
  lay->addWidget(wheelBox);
  lay->addWidget(error_);
  lay->addWidget(buttons_);

  connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(name_, &QLineEdit::textChanged, this, &AddModelDialog::validate);
  connect(form_, &WheelDataForm::changed, this, &AddModelDialog::validate);
  validate();
}

void AddModelDialog::validate() {
  std::string err = manager_.validateName(name_->text().toStdString());
  const bool nameEmpty = name_->text().trimmed().isEmpty();   // no nagging before the user typed anything
  std::string shown = nameEmpty ? "" : err;
  const std::string wheelErr = wm::validate(form_->data());
  if (shown.empty() && !wheelErr.empty()) shown = wheelErr;
  if (err.empty()) err = wheelErr;
  error_->setText(QString::fromStdString(shown));
  buttons_->button(QDialogButtonBox::Ok)->setEnabled(err.empty());
}

QString AddModelDialog::modelName() const { return name_->text().trimmed(); }
WheelData AddModelDialog::wheelData() const { return form_->data(); }

}  // namespace wm
