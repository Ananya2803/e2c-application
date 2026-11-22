#include "ui/main_window/InitialWindowGeometry.h"

#include <algorithm>

namespace e2c::ui::main_window {

InitialWindowPlacement initialWindowPlacement(const QRect& availableGeometry,
                                              const QSize& preferredClientSize,
                                              const QSize& frameAllowance) {
  InitialWindowPlacement placement;
  placement.clientSize = preferredClientSize;

  if (!availableGeometry.isValid() || availableGeometry.isEmpty()) {
    placement.framePosition = availableGeometry.topLeft();
    return placement;
  }

  const QSize usableClientSize(std::max(1, availableGeometry.width() - frameAllowance.width()),
                               std::max(1, availableGeometry.height() - frameAllowance.height()));

  if (preferredClientSize.width() > usableClientSize.width() ||
      preferredClientSize.height() > usableClientSize.height()) {
    placement.maximized = true;
    placement.clientSize = preferredClientSize.boundedTo(usableClientSize);
  }

  const QSize frameSize = placement.clientSize + frameAllowance;
  placement.framePosition =
      availableGeometry.topLeft() +
      QPoint(std::max(0, (availableGeometry.width() - frameSize.width()) / 2),
             std::max(0, (availableGeometry.height() - frameSize.height()) / 2));
  return placement;
}

} // namespace e2c::ui::main_window
