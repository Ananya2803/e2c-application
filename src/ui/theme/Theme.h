#pragma once

#include "ui/theme/ThemeTokens.h"

#include <QPalette>
#include <QString>

class QSettings;
class QVariant;
class QWidget;

namespace e2c::ui::theme {

// Semantic colour role a widget opts into with setTone(); the app stylesheet maps it to a token.
enum class Tone {
  None,
  Nominal,
  Caution,
  Critical,
  Offline,
  Accent,
};

inline constexpr char kThemeSettingsKey[] = "ui/theme";
inline constexpr char kTonePropertyName[] = "tone";

// Applies `theme` to the whole application (style, palette and stylesheet). Every open window
// and dialog restyles immediately.
void applyTheme(ThemeId theme);
// The theme last applied with applyTheme(), or System if none was applied yet.
ThemeId currentTheme();
// The base widget style in use: Fusion for Dark/Day, the platform style for System.
QString appliedStyleName();
// Tokens of the applied theme (System resolves against the native palette).
ThemeTokens currentThemeTokens();
ThemeTokens themeTokens(ThemeId theme, const QPalette& nativePalette);

// The stylesheet generated from `tokens`: the token-driven state rules (tones, voice states,
// overlays), plus surface rules such as tooltips when `styleSurfaces` (Dark and Day; System
// leaves surfaces native). Dark and Day also colour surfaces through buildPalette().
QString buildStyleSheet(const ThemeTokens& tokens, bool styleSurfaces);
// Cards, tabs, buttons, inputs, lists and scroll bars for Dark and Day: resources/theme/
// structure.qss with every colour role filled from `tokens`. Part of buildStyleSheet() whenever
// `styleSurfaces` is set.
QString structureStyleSheet(const ThemeTokens& tokens);
QPalette buildPalette(const ThemeTokens& tokens);

ThemeId loadThemePreference(const QSettings& settings);
void saveThemePreference(QSettings& settings, ThemeId theme);

QString toneName(Tone tone);
void setTone(QWidget* widget, Tone tone);
// Sets a dynamic property that the app stylesheet selects on, and repolishes the widget so the
// change shows without a theme switch. An invalid value removes the property.
void setStyleProperty(QWidget* widget, const char* name, const QVariant& value);

} // namespace e2c::ui::theme
