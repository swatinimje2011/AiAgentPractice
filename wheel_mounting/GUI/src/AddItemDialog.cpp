#include "GUI/AddItemDialog.h"

#include <QDialogButtonBox>
#include <QIcon>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace wm {

AddItemDialog::AddItemDialog(const QString& windowTitle, const QString& listLabel, std::vector<ItemType> types,
                             NameFn validator, NameFn suggester, QWidget* parent)
    : QDialog(parent), validateFn_(std::move(validator)), suggestFn_(std::move(suggester)) {
  setWindowTitle(windowTitle);
  setMinimumWidth(460);

  types_ = new QListWidget;
  types_->setIconSize(QSize(72, 72));
  types_->setWordWrap(true);
  types_->setMinimumHeight(3 * 96 + 8);  // all current types visible without scrolling
  for (const auto& t : types) {
    auto* item = new QListWidgetItem(t.title + "\n    " + t.description);
    item->setData(Qt::UserRole, t.id);
    item->setIcon(QIcon(t.picture));
    item->setSizeHint(QSize(0, 96));
    types_->addItem(item);
  }

  name_ = new QLineEdit;
  name_->setPlaceholderText("Unique name");
  name_->setMaxLength(40);

  error_ = new QLabel;
  error_->setStyleSheet("color: #c0392b;");

  buttons_ = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
  types_->setCurrentRow(0);

  auto* lay = new QVBoxLayout(this);
  lay->addWidget(new QLabel(listLabel));
  lay->addWidget(types_);
  lay->addWidget(new QLabel("Name:"));
  lay->addWidget(name_);
  lay->addWidget(error_);
  lay->addWidget(buttons_);

  connect(buttons_, &QDialogButtonBox::accepted, this, &QDialog::accept);
  connect(buttons_, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(name_, &QLineEdit::textChanged, this, &AddItemDialog::validate);
  connect(types_, &QListWidget::currentRowChanged, this, [this] {
    applySuggestedName();
    validate();
  });
  applySuggestedName();
  validate();
}

// Prefill "Ensenso_1" / "KUKA_1" ... unless the user typed their own name.
void AddItemDialog::applySuggestedName() {
  if (!name_->text().isEmpty() && name_->text() != lastSuggestion_) return;
  lastSuggestion_ = QString::fromStdString(suggestFn_(typeId().toStdString()));
  name_->setText(lastSuggestion_);
  name_->selectAll();
}

void AddItemDialog::validate() {
  const std::string err = validateFn_(name_->text().toStdString());
  // Don't nag with "enter a name" before the user typed anything.
  error_->setText(name_->text().isEmpty() ? QString() : QString::fromStdString(err));
  buttons_->button(QDialogButtonBox::Ok)->setEnabled(err.empty() && types_->currentItem());
}

QString AddItemDialog::typeId() const {
  return types_->currentItem() ? types_->currentItem()->data(Qt::UserRole).toString() : QString();
}

QString AddItemDialog::itemName() const { return name_->text().trimmed(); }

}  // namespace wm
