#pragma once
#include <QDialog>
#include <QPixmap>
#include <QString>
#include <functional>
#include <string>
#include <vector>

class QLabel;
class QLineEdit;
class QListWidget;
class QDialogButtonBox;

namespace wm {

/// One selectable type in the dialog (sensor type, interface type, ...).
struct ItemType {
  QString id, title, description;
  QPixmap picture;
};

/// Generic "pick a type and give it a unique name" dialog.
/// The owner supplies the name validator and the default-name suggester.
class AddItemDialog : public QDialog {
  Q_OBJECT
 public:
  using NameFn = std::function<std::string(const std::string&)>;  // validator: "" = ok; suggester: typeId -> name

  AddItemDialog(const QString& windowTitle, const QString& listLabel, std::vector<ItemType> types,
                NameFn validator, NameFn suggester, QWidget* parent = nullptr);
  QString typeId() const;
  QString itemName() const;

 private:
  void validate();
  void applySuggestedName();

  NameFn validateFn_, suggestFn_;
  QListWidget* types_;
  QLineEdit* name_;
  QLabel* error_;
  QString lastSuggestion_;
  QDialogButtonBox* buttons_;
};

}  // namespace wm
