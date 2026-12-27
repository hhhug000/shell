#pragma once

#include <qfuture.h>
#include <qimage.h>
#include <qstring.h>

namespace caelestia::shell::components {

// A picture of a whole screen from KWin, which has its own service for it in place of the Wayland
// protocols the lib takes them with. A null image when it could not be taken
QFuture<QImage> captureWithKWin(const QString& screen);

} // namespace caelestia::shell::components
