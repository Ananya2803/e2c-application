#pragma once

#include <QPoint>
#include <QRect>
#include <QSize>

namespace e2c::ui::main_window {

// Where and how big the main window should first appear on a screen.
struct InitialWindowPlacement {
  // Top-left corner of the window frame (what QWidget::move() takes for a top-level window).
  QPoint framePosition;
  // Size of the window contents, excluding the frame (what QWidget::resize() takes).
  QSize clientSize;
  // True when the preferred size does not fit and the window should open maximised.
  // clientSize/framePosition then describe the restored (un-maximised) geometry.
  bool maximized = false;
};

// Picks the initial main-window placement for a screen whose available area is
// `availableGeometry`. `frameAllowance` is the space reserved for the window frame (title bar
// and borders), which is not known before the window is shown.
//
// When the preferred size plus the frame fits, the window keeps the preferred size and is
// centred. Otherwise it opens maximised, with a restored size shrunk to fit the screen.
InitialWindowPlacement initialWindowPlacement(const QRect& availableGeometry,
                                              const QSize& preferredClientSize,
                                              const QSize& frameAllowance);

} // namespace e2c::ui::main_window
