#include "GUI/WheelDataForm.h"

#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QSignalBlocker>
#include <QSpinBox>

namespace wm {

namespace {
struct Preset { const char* name; int bolts; double pcd; };
const Preset kPresets[] = {{"5 x 112 (VW, Audi, Mercedes)", 5, 112}, {"5 x 114.3 (Toyota, Ford, Honda)", 5, 114.3},
                           {"5 x 120 (BMW)", 5, 120},                {"5 x 108 (Ford, Volvo, Peugeot)", 5, 108},
                           {"5 x 100 (Subaru, VW Polo)", 5, 100},   {"4 x 100 (small cars)", 4, 100},
                           {"4 x 108", 4, 108},                      {"6 x 139.7 (pick-ups)", 6, 139.7}};

QDoubleSpinBox* spin(const char* name, double lo, double hi, double step, int decimals, const char* suffix) {
  auto* s = new QDoubleSpinBox;
  s->setObjectName(name);
  s->setRange(lo, hi);
  s->setSingleStep(step);
  s->setDecimals(decimals);
  s->setSuffix(suffix);
  return s;
}
}  // namespace

WheelDataForm::WheelDataForm(QWidget* parent) : QWidget(parent) {
  rimDiameter_ = spin("rimDiameter", 12, 24, 1, 1, " inch");
  rimWidth_ = spin("rimWidth", 4, 14, 0.5, 1, " inch");
  boltCount_ = new QSpinBox;
  boltCount_->setObjectName("boltCount");
  boltCount_->setRange(3, 8);
  pcd_ = spin("pcd", 90, 200, 0.1, 1, " mm");
  holeDia_ = spin("holeDiameter", 10, 25, 0.5, 1, " mm");
  bore_ = spin("centreBore", 50, 140, 0.1, 1, " mm");
  et_ = spin("offsetEt", -30, 70, 1, 0, " mm");

  preset_ = new QComboBox;
  preset_->setObjectName("presetCombo");
  preset_->addItem("Custom");
  for (const auto& p : kPresets) preset_->addItem(p.name);

  auto* form = new QFormLayout(this);
  form->setContentsMargins(0, 0, 0, 0);
  form->addRow("Rim diameter:", rimDiameter_);
  form->addRow("Rim width:", rimWidth_);
  form->addRow("Bolt pattern:", preset_);
  form->addRow("Bolt count:", boltCount_);
  form->addRow("Bolt circle (PCD):", pcd_);
  form->addRow("Bolt hole diameter:", holeDia_);
  form->addRow("Centre bore:", bore_);
  form->addRow("Offset (ET):", et_);

  setData(WheelData{});

  connect(preset_, &QComboBox::activated, this, [this](int i) {
    if (i > 0) applyPreset(i - 1);
    emit changed();
  });
  auto edited = [this] {
    // the preset label only stays while the pattern still matches it
    QSignalBlocker b(preset_);
    preset_->setCurrentIndex(0);
    for (size_t i = 0; i < std::size(kPresets); ++i)
      if (boltCount_->value() == kPresets[i].bolts && std::abs(pcd_->value() - kPresets[i].pcd) < 0.05) preset_->setCurrentIndex(int(i) + 1);
    emit changed();
  };
  for (auto* s : {rimDiameter_, rimWidth_, pcd_, holeDia_, bore_, et_}) connect(s, &QDoubleSpinBox::valueChanged, this, edited);
  connect(boltCount_, &QSpinBox::valueChanged, this, edited);
}

void WheelDataForm::applyPreset(int i) {
  boltCount_->setValue(kPresets[i].bolts);   // these emit valueChanged -> edited() selects the matching preset again
  pcd_->setValue(kPresets[i].pcd);
}

WheelData WheelDataForm::data() const {
  WheelData d;
  d.rimDiameterInch = rimDiameter_->value();
  d.rimWidthInch = rimWidth_->value();
  d.boltCount = boltCount_->value();
  d.boltCirclePcdMm = pcd_->value();
  d.boltHoleDiameterMm = holeDia_->value();
  d.centreBoreMm = bore_->value();
  d.offsetEtMm = et_->value();
  return d;
}

void WheelDataForm::setData(const WheelData& d) {
  QSignalBlocker b1(rimDiameter_), b2(rimWidth_), b3(boltCount_), b4(pcd_), b5(holeDia_), b6(bore_), b7(et_), b8(preset_);
  rimDiameter_->setValue(d.rimDiameterInch);
  rimWidth_->setValue(d.rimWidthInch);
  boltCount_->setValue(d.boltCount);
  pcd_->setValue(d.boltCirclePcdMm);
  holeDia_->setValue(d.boltHoleDiameterMm);
  bore_->setValue(d.centreBoreMm);
  et_->setValue(d.offsetEtMm);
  preset_->setCurrentIndex(0);
  for (size_t i = 0; i < std::size(kPresets); ++i)
    if (d.boltCount == kPresets[i].bolts && std::abs(d.boltCirclePcdMm - kPresets[i].pcd) < 0.05) preset_->setCurrentIndex(int(i) + 1);
}

void WheelDataForm::setReadOnly(bool ro) {
  for (auto* s : {rimDiameter_, rimWidth_, pcd_, holeDia_, bore_, et_}) { s->setReadOnly(ro); s->setButtonSymbols(ro ? QAbstractSpinBox::NoButtons : QAbstractSpinBox::UpDownArrows); }
  boltCount_->setReadOnly(ro);
  boltCount_->setButtonSymbols(ro ? QAbstractSpinBox::NoButtons : QAbstractSpinBox::UpDownArrows);
  preset_->setEnabled(!ro);
}

}  // namespace wm
