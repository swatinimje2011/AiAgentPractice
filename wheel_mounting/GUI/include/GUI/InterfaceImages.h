#pragma once
#include <QPixmap>
#include <QString>

namespace wm {

/// Picture of a communication-interface type ("kuka", "abb", "plc64").
/// Uses GUI/resources/interfaces/<typeId>.png if present, otherwise a built-in illustration.
QPixmap interfaceImage(const QString& typeId, int size);

}  // namespace wm
