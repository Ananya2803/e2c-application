#include "ui/theme/Theme.h"

#include <QApplication>
#include <QSettings>
#include <QStyle>
#include <QStyleFactory>
#include <QVariant>
#include <QWidget>

namespace e2c::ui::theme {

namespace {

constexpr char kFusionStyleName[] = "fusion";

struct NativeLook {
  bool captured = false;
  QString styleName;
  QPalette palette;
};

// Name of the base style this module last set. QApplication::style() can't report it once a
// stylesheet is set, because it then returns the stylesheet wrapper.
QString& baseStyleName() {
  static QString name;
  return name;
}

NativeLook& nativeLook() {
  static NativeLook look;
  return look;
}

ThemeId& appliedTheme() {
  static ThemeId theme = ThemeId::System;
  return theme;
}

// Remembers the platform style and palette before the first theme replaces them, so the System
// theme can restore the native look.
void captureNativeLook() {
  auto& look = nativeLook();
  if (look.captured || qApp == nullptr) {
    return;
  }
  look.captured = true;
  look.styleName = QApplication::style() != nullptr ? QApplication::style()->name() : QString();
  look.palette = QApplication::palette();
  baseStyleName() = look.styleName;
}

void setApplicationStyle(const QString& styleName) {
  if (styleName.isEmpty() || baseStyleName().compare(styleName, Qt::CaseInsensitive) == 0) {
    return;
  }
  if (QStyle* style = QStyleFactory::create(styleName)) {
    QApplication::setStyle(style);
    baseStyleName() = styleName;
  }
}

QString rgba(const QColor& color) {
  if (color.alpha() == 255) {
    return color.name(QColor::HexRgb);
  }
  return QString("rgba(%1, %2, %3, %4)")
      .arg(color.red())
      .arg(color.green())
      .arg(color.blue())
      .arg(color.alpha());
}

// Black or white, whichever reads better on `fill`.
QColor readableOn(const QColor& fill) {
  const QColor black(Qt::black);
  const QColor white(Qt::white);
  return contrastRatio(black, fill) >= contrastRatio(white, fill) ? black : white;
}

QString toneRule(Tone tone, const QColor& color) {
  return QString("*[%1=\"%2\"] { color: %3; }\n")
      .arg(QString::fromLatin1(kTonePropertyName), toneName(tone), rgba(color));
}

} // namespace

ThemeTokens themeTokens(ThemeId theme, const QPalette& nativePalette) {
  switch (theme) {
  case ThemeId::Dark:
    return darkThemeTokens();
  case ThemeId::Day:
    return dayThemeTokens();
  case ThemeId::System:
    return systemThemeTokens(nativePalette);
  }
  return darkThemeTokens();
}

QPalette buildPalette(const ThemeTokens& tokens) {
  QPalette palette;
  palette.setColor(QPalette::Window, tokens.background);
  palette.setColor(QPalette::WindowText, tokens.textPrimary);
  palette.setColor(QPalette::Base, tokens.surface);
  palette.setColor(QPalette::AlternateBase, tokens.raisedSurface);
  palette.setColor(QPalette::ToolTipBase, tokens.raisedSurface);
  palette.setColor(QPalette::ToolTipText, tokens.textPrimary);
  palette.setColor(QPalette::PlaceholderText, tokens.textMuted);
  palette.setColor(QPalette::Text, tokens.textPrimary);
  palette.setColor(QPalette::Button, tokens.raisedSurface);
  palette.setColor(QPalette::ButtonText, tokens.textPrimary);
  palette.setColor(QPalette::BrightText, tokens.statusCritical);
  palette.setColor(QPalette::Light, tokens.raisedSurface.lighter(130));
  palette.setColor(QPalette::Midlight, tokens.raisedSurface.lighter(115));
  palette.setColor(QPalette::Mid, tokens.border);
  palette.setColor(QPalette::Dark, tokens.border.darker(130));
  palette.setColor(QPalette::Shadow, tokens.background.darker(160));
  palette.setColor(QPalette::Highlight, tokens.accent);
  palette.setColor(QPalette::HighlightedText, tokens.textOnAccent);
  palette.setColor(QPalette::Link, tokens.accent);
  palette.setColor(QPalette::LinkVisited, tokens.accent);

  palette.setColor(QPalette::Disabled, QPalette::WindowText, tokens.textMuted);
  palette.setColor(QPalette::Disabled, QPalette::Text, tokens.textMuted);
  palette.setColor(QPalette::Disabled, QPalette::ButtonText, tokens.textMuted);
  palette.setColor(QPalette::Disabled, QPalette::Button, tokens.surface);
  palette.setColor(QPalette::Disabled, QPalette::Highlight, tokens.border);
  return palette;
}

QString buildStyleSheet(const ThemeTokens& tokens, bool styleSurfaces) {
  QString sheet;
  if (styleSurfaces) {
    sheet += QString("QToolTip { color: %1; background-color: %2; border: 1px solid %3; }\n")
                 .arg(rgba(tokens.textPrimary), rgba(tokens.raisedSurface), rgba(tokens.border));
  }

  sheet += toneRule(Tone::Nominal, tokens.statusNominal);
  sheet += toneRule(Tone::Caution, tokens.statusCaution);
  sheet += toneRule(Tone::Critical, tokens.statusCritical);
  sheet += toneRule(Tone::Offline, tokens.statusOffline);
  sheet += toneRule(Tone::Accent, tokens.accent);

  const QString micRule =
      "QToolButton#voiceMicButton[voiceState=\"%1\"] { %2; border-radius: 4px; }\n";
  const auto filled = [](const QColor& fill) {
    return QString("background-color: %1; color: %2").arg(rgba(fill), rgba(readableOn(fill)));
  };
  sheet += micRule.arg("recording", filled(tokens.statusCritical));
  sheet += micRule.arg("busy", filled(tokens.statusCaution));
  sheet += micRule.arg("confirm", filled(tokens.accent));
  sheet += micRule.arg("executing", filled(tokens.statusNominal));
  sheet += micRule.arg("error", "border: 1px solid " + rgba(tokens.statusCritical));

  sheet += QString("QFrame#voiceConfirmCard { border: 1px solid %1; border-radius: 4px; }\n")
               .arg(rgba(tokens.accent));
  sheet += QString("QLabel#videoFeedOverlay { background-color: %1; color: %2; }\n")
               .arg(rgba(tokens.overlayScrim), rgba(tokens.overlayText));
  sheet += "QPushButton[cardLink=\"true\"] { text-align: left; }\n";
  return sheet;
}

void applyTheme(ThemeId theme) {
  if (qApp == nullptr) {
    return;
  }
  captureNativeLook();
  const auto& look = nativeLook();

  const bool system = theme == ThemeId::System;
  if (system) {
    setApplicationStyle(look.styleName);
    // A default-constructed palette drops the override, so the platform palette (including its
    // own light/dark switching) applies again.
    QApplication::setPalette(QPalette());
  } else {
    setApplicationStyle(QString::fromLatin1(kFusionStyleName));
    QApplication::setPalette(buildPalette(themeTokens(theme, look.palette)));
  }
  // System leaves surfaces such as tooltips native and takes its accent from the live palette.
  const QPalette& nativePalette = system ? QApplication::palette() : look.palette;
  qApp->setStyleSheet(buildStyleSheet(themeTokens(theme, nativePalette), !system));
  appliedTheme() = theme;
}

ThemeId currentTheme() {
  return appliedTheme();
}

QString appliedStyleName() {
  return baseStyleName();
}

ThemeTokens currentThemeTokens() {
  return themeTokens(appliedTheme(), QApplication::palette());
}

ThemeId loadThemePreference(const QSettings& settings) {
  return themeFromKey(settings.value(QString::fromLatin1(kThemeSettingsKey)).toString())
      .value_or(kDefaultTheme);
}

void saveThemePreference(QSettings& settings, ThemeId theme) {
  settings.setValue(QString::fromLatin1(kThemeSettingsKey), themeKey(theme));
}

QString toneName(Tone tone) {
  switch (tone) {
  case Tone::None:
    return QString();
  case Tone::Nominal:
    return QStringLiteral("nominal");
  case Tone::Caution:
    return QStringLiteral("caution");
  case Tone::Critical:
    return QStringLiteral("critical");
  case Tone::Offline:
    return QStringLiteral("offline");
  case Tone::Accent:
    return QStringLiteral("accent");
  }
  return QString();
}

void setTone(QWidget* widget, Tone tone) {
  const QString name = toneName(tone);
  setStyleProperty(widget, kTonePropertyName, name.isEmpty() ? QVariant() : QVariant(name));
}

void setStyleProperty(QWidget* widget, const char* name, const QVariant& value) {
  if (widget == nullptr || widget->property(name) == value) {
    return;
  }
  widget->setProperty(name, value);
  if (QStyle* style = widget->style()) {
    style->unpolish(widget);
    style->polish(widget);
  }
  widget->update();
}

} // namespace e2c::ui::theme
