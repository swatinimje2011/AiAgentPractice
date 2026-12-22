#pragma once
#include <QDialog>
#include <QString>

#include "Model/WheelData.h"

class QDialogButtonBox;
class QLabel;
class QLineEdit;

namespace wm {

class ModelManager;
class WheelDataForm;

/// "Add Model": a unique name plus the Wheel Data. OK stays disabled until both are valid.
class AddModelDialog : public QDialog {
  Q_OBJECT
 public:
  explicit AddModelDialog(const ModelManager& manager, QWidget* parent = nullptr);
  QString modelName() const;
  WheelData wheelData() const;

 private:
  void validate();

  const ModelManager& manager_;
  QLineEdit* name_;
  WheelDataForm* form_;
  QLabel* error_;
  QDialogButtonBox* buttons_;
};

}  // namespace wm
