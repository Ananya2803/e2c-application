#pragma once

#include <QColor>
#include <QPalette>
#include <QString>

#include <array>
#include <optional>

namespace e2c::ui::theme {

enum class ThemeId {
  Dark, // default operational theme
  Day,  // high contrast, readable in sunlight
  System,
};

inline constexpr ThemeId kDefaultTheme = ThemeId::Dark;
inline constexpr int kAssetColorCount = 10;

// Colour tokens for one theme. Status colours keep their meaning in every theme: green nominal,
// amber caution, red critical, grey offline.
struct ThemeTokens {
  QColor background;
  QColor surface;
  QColor raisedSurface;
  QColor border;
  QColor textPrimary;
  QColor textSecondary;
  QColor textMuted;
  QColor accent;
  QColor textOnAccent;
  QColor statusNominal;
  QColor statusCaution;
  QColor statusCritical;
  QColor statusOffline;
  QColor overlayScrim;
  QColor overlayText;
  std::array<QColor, kAssetColorCount> assetColors;
};

ThemeTokens darkThemeTokens();
ThemeTokens dayThemeTokens();
// The System theme keeps the platform look: its neutral tokens come from the native palette.
ThemeTokens systemThemeTokens(const QPalette& nativePalette);

// Stable key used in settings ("dark", "day", "system").
QString themeKey(ThemeId theme);
std::optional<ThemeId> themeFromKey(const QString& key);
QString themeDisplayName(ThemeId theme);

// WCAG 2.x contrast ratio between two opaque colours (1.0 to 21.0).
double contrastRatio(const QColor& first, const QColor& second);

} // namespace e2c::ui::theme
