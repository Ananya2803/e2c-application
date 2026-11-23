#include "ui/theme/ThemeTokens.h"

#include <algorithm>
#include <cmath>

namespace e2c::ui::theme {

namespace {

QColor hex(const char* value) {
  return QColor(QString::fromLatin1(value));
}

double linearChannel(double channel) {
  return channel <= 0.04045 ? channel / 12.92 : std::pow((channel + 0.055) / 1.055, 2.4);
}

double relativeLuminance(const QColor& color) {
  return 0.2126 * linearChannel(color.redF()) + 0.7152 * linearChannel(color.greenF()) +
         0.0722 * linearChannel(color.blueF());
}

} // namespace

ThemeTokens darkThemeTokens() {
  ThemeTokens tokens;
  tokens.background = hex("#0d1117");
  tokens.surface = hex("#161b22");
  tokens.raisedSurface = hex("#21262d");
  tokens.border = hex("#3d444d");
  tokens.textPrimary = hex("#e6edf3");
  tokens.textSecondary = hex("#b7c0ca");
  tokens.textMuted = hex("#8b949e");
  tokens.accent = hex("#58a6ff");
  tokens.textOnAccent = hex("#0d1117");
  tokens.statusNominal = hex("#3fb950");
  tokens.statusCaution = hex("#e3a008");
  tokens.statusCritical = hex("#f85149");
  tokens.statusOffline = hex("#8b949e");
  tokens.overlayScrim = QColor(0, 0, 0, 160);
  tokens.overlayText = hex("#ffffff");
  tokens.assetColors = {hex("#58a6ff"), hex("#ff9f43"), hex("#3fd68c"), hex("#ff6b9a"),
                        hex("#b18cff"), hex("#2fd4e0"), hex("#ffd43b"), hex("#c8a27a"),
                        hex("#a3e05e"), hex("#f0a6ff")};
  return tokens;
}

ThemeTokens dayThemeTokens() {
  ThemeTokens tokens;
  tokens.background = hex("#eef1f4");
  tokens.surface = hex("#ffffff");
  tokens.raisedSurface = hex("#e3e8ed");
  tokens.border = hex("#6b7785");
  tokens.textPrimary = hex("#0a0f14");
  tokens.textSecondary = hex("#27313b");
  tokens.textMuted = hex("#4a5562");
  tokens.accent = hex("#0a58ca");
  tokens.textOnAccent = hex("#ffffff");
  tokens.statusNominal = hex("#146c2e");
  tokens.statusCaution = hex("#8a5300");
  tokens.statusCritical = hex("#b42318");
  tokens.statusOffline = hex("#585e66");
  tokens.overlayScrim = QColor(0, 0, 0, 160);
  tokens.overlayText = hex("#ffffff");
  tokens.assetColors = {hex("#0a58ca"), hex("#c2410c"), hex("#15803d"), hex("#be185d"),
                        hex("#6d28d9"), hex("#0e7490"), hex("#8a6100"), hex("#7c2d12"),
                        hex("#4d7c0f"), hex("#a21caf")};
  return tokens;
}

ThemeTokens systemThemeTokens(const QPalette& nativePalette) {
  ThemeTokens tokens;
  tokens.background = nativePalette.color(QPalette::Window);
  tokens.surface = nativePalette.color(QPalette::Base);
  tokens.raisedSurface = nativePalette.color(QPalette::Button);
  tokens.border = nativePalette.color(QPalette::Mid);
  tokens.textPrimary = nativePalette.color(QPalette::WindowText);
  tokens.textSecondary = nativePalette.color(QPalette::Text);
  tokens.textMuted = nativePalette.color(QPalette::PlaceholderText);
  tokens.accent = nativePalette.color(QPalette::Highlight);
  tokens.textOnAccent = nativePalette.color(QPalette::HighlightedText);
  // The status colours the app used before themes existed.
  tokens.statusNominal = hex("#2f9e44");
  tokens.statusCaution = hex("#f08c00");
  tokens.statusCritical = hex("#ef4444");
  tokens.statusOffline = hex("#868e96");
  tokens.overlayScrim = QColor(0, 0, 0, 160);
  tokens.overlayText = hex("#ffffff");
  tokens.assetColors = darkThemeTokens().assetColors;
  return tokens;
}

QString themeKey(ThemeId theme) {
  switch (theme) {
  case ThemeId::Dark:
    return QStringLiteral("dark");
  case ThemeId::Day:
    return QStringLiteral("day");
  case ThemeId::System:
    return QStringLiteral("system");
  }
  return QStringLiteral("dark");
}

std::optional<ThemeId> themeFromKey(const QString& key) {
  for (const ThemeId theme : {ThemeId::Dark, ThemeId::Day, ThemeId::System}) {
    if (key.compare(themeKey(theme), Qt::CaseInsensitive) == 0) {
      return theme;
    }
  }
  return std::nullopt;
}

QString themeDisplayName(ThemeId theme) {
  switch (theme) {
  case ThemeId::Dark:
    return QStringLiteral("Dark");
  case ThemeId::Day:
    return QStringLiteral("Day");
  case ThemeId::System:
    return QStringLiteral("System");
  }
  return QStringLiteral("Dark");
}

double contrastRatio(const QColor& first, const QColor& second) {
  const double a = relativeLuminance(first);
  const double b = relativeLuminance(second);
  return (std::max(a, b) + 0.05) / (std::min(a, b) + 0.05);
}

} // namespace e2c::ui::theme
