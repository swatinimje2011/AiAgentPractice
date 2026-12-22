#pragma once
#include <QDialog>
#include <QString>

class QDialogButtonBox;
class QLabel;
class QLineEdit;

namespace wm {

class ApplicationManager;

/// "Add App": just a unique name; ZeroMeasurement, sensor and interface are chosen on the App's page.
class AddAppDialog : public QDialog {
  Q_OBJECT
 public:
  explicit AddAppDialog(const ApplicationManager& manager, QWidget* parent = nullptr);
  QString appName() const;

 private:
  void validate();

  const ApplicationManager& manager_;
  QLineEdit* name_;
  QLabel* error_;
  QDialogButtonBox* buttons_;
};

}  // namespace wm
