#pragma once

namespace e2c::ui::theme {

inline constexpr int kShellPadding = 12;
inline constexpr int kShellSpacing = 10;
inline constexpr int kSplitterHandleWidth = 10;
// Default widths of the side panels next to the map, applied once the main window is laid out.
inline constexpr int kDefaultAssetRosterWidth = 300;
inline constexpr int kDefaultMapSidebarWidth = 360;

inline constexpr int kPanelCompactPadding = 4;
inline constexpr int kPanelPadding = 10;
inline constexpr int kPanelContentPadding = 12;
inline constexpr int kPanelSpacing = 12;
inline constexpr int kPanelContentSpacing = 10;
inline constexpr int kCompactSpacing = 8;
inline constexpr int kZeroSpacing = 0;
// Minimum touch target for anything an operator presses, including on field touchscreens.
inline constexpr int kMinTouchTarget = 40;
inline constexpr int kCommandButtonMinHeight = kMinTouchTarget;
inline constexpr int kPrimaryButtonHeight = kMinTouchTarget;

inline constexpr int kTopBarSpacing = 12;

inline constexpr int kStatusStripHorizontalPadding = 10;
inline constexpr int kStatusStripVerticalPadding = 2;
inline constexpr int kStatusStripSpacing = 8;

} // namespace e2c::ui::theme
