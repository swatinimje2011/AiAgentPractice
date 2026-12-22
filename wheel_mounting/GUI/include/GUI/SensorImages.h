#pragma once
#include <QIcon>
#include <QPixmap>
#include <QString>

namespace wm {

/// Picture of a sensor type (typeId = ISensor::id(), e.g. "sim_ensenso").
/// Uses GUI/resources/sensors/<typeId>.png if present, otherwise a built-in illustration.
QPixmap sensorImage(const QString& typeId, int size);

/// Copy of `base` with a status dot in the top-right corner: green = connected, red = disconnected.
QPixmap withStatusDot(const QPixmap& base, bool connected);

/// Trash-can icon, drawn by us so it looks the same on every desktop theme.
QIcon trashIcon();

}  // namespace wm
