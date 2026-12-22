#pragma once
#include <QPixmap>

#include "Model/WheelData.h"

namespace wm {

/// Drawn picture of a wheel: rim, centre bore and as many bolt holes as the Wheel Data has.
QPixmap wheelImage(const WheelData& wheel, int size);

/// Drawn picture for an App (a job sheet with a small wheel).
QPixmap appImage(int size);

}  // namespace wm
