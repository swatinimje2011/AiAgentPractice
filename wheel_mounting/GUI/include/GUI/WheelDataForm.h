#pragma once
#include <QWidget>

#include "Model/WheelData.h"

class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

namespace wm {

/// The Wheel Data input fields (rim size, bolt pattern, bore, offset) with a bolt-pattern preset list.
/// Used by the Add Model dialog and the model's Properties tab.
class WheelDataForm : public QWidget {
  Q_OBJECT
 public:
  explicit WheelDataForm(QWidget* parent = nullptr);

  WheelData data() const;
  void setData(const WheelData& d);       ///< does not emit changed()
  void setReadOnly(bool ro);

 signals:
  void changed();                         ///< the user edited a value

 private:
  void applyPreset(int index);

  QComboBox* preset_;
  QDoubleSpinBox *rimDiameter_, *rimWidth_, *pcd_, *holeDia_, *bore_, *et_;
  QSpinBox* boltCount_;
};

}  // namespace wm
