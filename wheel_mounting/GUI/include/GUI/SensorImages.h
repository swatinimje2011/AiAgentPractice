#pragma once
#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

#include "Calibration/CalibrationSession.h"

namespace wm {

/// Picture of a sensor type (typeId = ISensor::id(), e.g. "sim_ensenso").
/// Uses GUI/resources/sensors/<typeId>.png if present, otherwise a built-in illustration.
QPixmap sensorImage(const QString& typeId, int size);

/// Colour of the "Connected" dot: green = connected, red = disconnected.
QColor connectionColor(bool connected);

/// Small round dot in the given colour (used in front of the status texts).
QPixmap dotPixmap(const QColor& color, int diameter = 12);

/// Colour and text of a calibration level: red = not calibrated, yellow = only intrinsic, green = fully calibrated.
QColor calibrationColor(CalibrationLevel level);
QString calibrationText(CalibrationLevel level);

/// Trash-can icon, drawn by us so it looks the same on every desktop theme.
QIcon trashIcon();

}  // namespace wm
