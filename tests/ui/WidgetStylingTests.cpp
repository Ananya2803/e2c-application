#include "ui/helpers/WidgetStyling.h"
#include "ui/panels/ControlPanel.h"
#include "ui/theme/Theme.h"
#include "ui/theme/ThemeTokens.h"

#include <QApplication>
#include <QDialog>
#include <QFont>
#include <QLabel>
#include <QRegularExpression>
#include <QSettings>
#include <QTemporaryDir>
#include <QtTest>

using e2c::ui::theme::ThemeId;
using e2c::ui::theme::ThemeTokens;

class WidgetStylingTests : public QObject {
  Q_OBJECT

private slots:
  void scalesPointSizedFontAndSetsBold();
  void scalesPixelSizedFontAndSetsBold();
  void looksUpTokensPerTheme();
  void themeKeysRoundTrip();
  void statusColoursKeepTheirMeaningInEveryTheme();
  void assetPaletteHasTenDistinctColours();
  void dayThemeMeetsWcagAaContrast();
  void persistsThemePreference();
  void switchingThemesRestylesOpenWidgets();
  void systemThemeRestoresNativeLook();
  void toneDrivesTokenColour();
  void styleSheetKeepsFilledStatesReadable();
  void darkAndDayCarryStructureFromTheirOwnTokens();
  void systemThemeLeavesStructureNative();
  void themedFontIsHeavierAndSystemRestoresIt();
  void controlPanelHintsShowWithoutAnAsset();
};

namespace {

const QList<ThemeId> kAllThemes = {ThemeId::Dark, ThemeId::Day, ThemeId::System};

ThemeTokens tokensFor(ThemeId theme) {
  return e2c::ui::theme::themeTokens(theme, QApplication::palette());
}

} // namespace

void WidgetStylingTests::scalesPointSizedFontAndSetsBold() {
  QFont font;
  font.setPointSizeF(10.0);
  font.setBold(false);

  const QFont scaled = e2c::ui::helpers::makeScaledBoldFont(font, 4.0, 7);

  QVERIFY(scaled.bold());
  QCOMPARE(scaled.pointSizeF(), 14.0);
  QVERIFY(!font.bold());
  QCOMPARE(font.pointSizeF(), 10.0);
}

void WidgetStylingTests::scalesPixelSizedFontAndSetsBold() {
  QFont font;
  font.setPixelSize(12);
  font.setBold(false);

  const QFont scaled = e2c::ui::helpers::makeScaledBoldFont(font, 4.0, 3);

  QVERIFY(scaled.bold());
  QCOMPARE(scaled.pixelSize(), 15);
}

void WidgetStylingTests::looksUpTokensPerTheme() {
  QCOMPARE(tokensFor(ThemeId::Dark).background, e2c::ui::theme::darkThemeTokens().background);
  QCOMPARE(tokensFor(ThemeId::Day).background, e2c::ui::theme::dayThemeTokens().background);
  QVERIFY(tokensFor(ThemeId::Dark).background.lightness() < 64);
  QVERIFY(tokensFor(ThemeId::Day).background.lightness() > 200);

  QPalette native;
  native.setColor(QPalette::Window, QColor("#123456"));
  native.setColor(QPalette::WindowText, QColor("#fedcba"));
  const ThemeTokens system = e2c::ui::theme::themeTokens(ThemeId::System, native);
  QCOMPARE(system.background, QColor("#123456"));
  QCOMPARE(system.textPrimary, QColor("#fedcba"));
}

void WidgetStylingTests::themeKeysRoundTrip() {
  for (const ThemeId theme : kAllThemes) {
    QCOMPARE(e2c::ui::theme::themeFromKey(e2c::ui::theme::themeKey(theme)), theme);
  }
  QCOMPARE(e2c::ui::theme::themeFromKey("DAY"), ThemeId::Day);
  QVERIFY(!e2c::ui::theme::themeFromKey("neon").has_value());
}

void WidgetStylingTests::statusColoursKeepTheirMeaningInEveryTheme() {
  auto hue = [](const QColor& color) { return color.toHsv().hsvHue(); };
  for (const ThemeId theme : kAllThemes) {
    const ThemeTokens tokens = tokensFor(theme);
    QVERIFY2(hue(tokens.statusNominal) >= 90 && hue(tokens.statusNominal) <= 160,
             qPrintable(e2c::ui::theme::themeKey(theme)));
    QVERIFY2(hue(tokens.statusCaution) >= 25 && hue(tokens.statusCaution) <= 50,
             qPrintable(e2c::ui::theme::themeKey(theme)));
    QVERIFY2(hue(tokens.statusCritical) <= 10 || hue(tokens.statusCritical) >= 345,
             qPrintable(e2c::ui::theme::themeKey(theme)));
    QVERIFY2(tokens.statusOffline.toHsv().hsvSaturation() < 50,
             qPrintable(e2c::ui::theme::themeKey(theme)));
  }
}

void WidgetStylingTests::assetPaletteHasTenDistinctColours() {
  for (const ThemeId theme : kAllThemes) {
    const auto colors = tokensFor(theme).assetColors;
    QCOMPARE(static_cast<int>(colors.size()), 10);
    for (std::size_t i = 0; i < colors.size(); ++i) {
      for (std::size_t j = i + 1; j < colors.size(); ++j) {
        const int distance = std::abs(colors[i].red() - colors[j].red()) +
                             std::abs(colors[i].green() - colors[j].green()) +
                             std::abs(colors[i].blue() - colors[j].blue());
        QVERIFY2(distance > 60, qPrintable(QString("%1: asset colours %2 and %3 too close")
                                               .arg(e2c::ui::theme::themeKey(theme))
                                               .arg(i)
                                               .arg(j)));
      }
    }
  }
}

void WidgetStylingTests::dayThemeMeetsWcagAaContrast() {
  QCOMPARE(qRound(e2c::ui::theme::contrastRatio(Qt::black, Qt::white) * 10), 210);

  const ThemeTokens day = e2c::ui::theme::dayThemeTokens();
  const QList<QColor> backgrounds = {day.background, day.surface, day.raisedSurface};
  const QList<QColor> foregrounds = {day.textPrimary,    day.textSecondary, day.textMuted,
                                     day.accent,         day.statusNominal, day.statusCaution,
                                     day.statusCritical, day.statusOffline};
  for (const QColor& background : backgrounds) {
    for (const QColor& foreground : foregrounds) {
      const double ratio = e2c::ui::theme::contrastRatio(foreground, background);
      QVERIFY2(
          ratio >= 4.5,
          qPrintable(QString("%1 on %2: %3").arg(foreground.name(), background.name()).arg(ratio)));
    }
    QVERIFY(e2c::ui::theme::contrastRatio(day.border, background) >= 3.0);
  }
  QVERIFY(e2c::ui::theme::contrastRatio(day.textOnAccent, day.accent) >= 4.5);
}

void WidgetStylingTests::persistsThemePreference() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  QSettings settings(dir.filePath("settings.ini"), QSettings::IniFormat);

  QCOMPARE(e2c::ui::theme::loadThemePreference(settings), e2c::ui::theme::kDefaultTheme);
  QCOMPARE(e2c::ui::theme::kDefaultTheme, ThemeId::Dark);

  e2c::ui::theme::saveThemePreference(settings, ThemeId::Day);
  settings.sync();
  QSettings reopened(dir.filePath("settings.ini"), QSettings::IniFormat);
  QCOMPARE(e2c::ui::theme::loadThemePreference(reopened), ThemeId::Day);

  reopened.setValue(e2c::ui::theme::kThemeSettingsKey, "not-a-theme");
  QCOMPARE(e2c::ui::theme::loadThemePreference(reopened), e2c::ui::theme::kDefaultTheme);
}

void WidgetStylingTests::switchingThemesRestylesOpenWidgets() {
  QDialog dialog;
  auto* label = new QLabel("status", &dialog);
  dialog.show();

  e2c::ui::theme::applyTheme(ThemeId::Dark);
  QCOMPARE(e2c::ui::theme::currentTheme(), ThemeId::Dark);
  QCOMPARE(dialog.palette().color(QPalette::Window), e2c::ui::theme::darkThemeTokens().background);
  QCOMPARE(label->palette().color(QPalette::WindowText),
           e2c::ui::theme::darkThemeTokens().textPrimary);
  QVERIFY(qApp->styleSheet().contains(e2c::ui::theme::darkThemeTokens().statusCritical.name()));

  e2c::ui::theme::applyTheme(ThemeId::Day);
  QCOMPARE(e2c::ui::theme::currentTheme(), ThemeId::Day);
  QCOMPARE(dialog.palette().color(QPalette::Window), e2c::ui::theme::dayThemeTokens().background);
  QCOMPARE(label->palette().color(QPalette::WindowText),
           e2c::ui::theme::dayThemeTokens().textPrimary);
  QVERIFY(qApp->styleSheet().contains(e2c::ui::theme::dayThemeTokens().statusCritical.name()));
  QVERIFY(!qApp->styleSheet().contains(e2c::ui::theme::darkThemeTokens().statusCritical.name()));
}

void WidgetStylingTests::systemThemeRestoresNativeLook() {
  e2c::ui::theme::applyTheme(ThemeId::System);
  const QString nativeStyle = e2c::ui::theme::appliedStyleName();
  QVERIFY(!nativeStyle.isEmpty());
  const QColor nativeWindow = QApplication::palette().color(QPalette::Window);

  e2c::ui::theme::applyTheme(ThemeId::Dark);
  QCOMPARE(e2c::ui::theme::appliedStyleName().toLower(), QString("fusion"));
  QVERIFY(QApplication::palette().color(QPalette::Window) != nativeWindow);

  e2c::ui::theme::applyTheme(ThemeId::System);
  QCOMPARE(e2c::ui::theme::currentTheme(), ThemeId::System);
  QCOMPARE(e2c::ui::theme::appliedStyleName(), nativeStyle);
  QCOMPARE(QApplication::palette().color(QPalette::Window), nativeWindow);
  QVERIFY(!QCoreApplication::testAttribute(Qt::AA_SetPalette));
}

void WidgetStylingTests::toneDrivesTokenColour() {
  QLabel label("lock");
  e2c::ui::theme::applyTheme(ThemeId::Day);
  label.show();

  e2c::ui::theme::setTone(&label, e2c::ui::theme::Tone::Caution);
  QCOMPARE(label.property(e2c::ui::theme::kTonePropertyName).toString(), QString("caution"));
  QCOMPARE(label.palette().color(QPalette::WindowText),
           e2c::ui::theme::dayThemeTokens().statusCaution);

  e2c::ui::theme::applyTheme(ThemeId::Dark);
  QCOMPARE(label.palette().color(QPalette::WindowText),
           e2c::ui::theme::darkThemeTokens().statusCaution);

  e2c::ui::theme::setTone(&label, e2c::ui::theme::Tone::None);
  QVERIFY(!label.property(e2c::ui::theme::kTonePropertyName).isValid());
  QCOMPARE(label.palette().color(QPalette::WindowText),
           e2c::ui::theme::darkThemeTokens().textPrimary);
}

void WidgetStylingTests::styleSheetKeepsFilledStatesReadable() {
  const ThemeTokens day = e2c::ui::theme::dayThemeTokens();
  const QString daySheet = e2c::ui::theme::buildStyleSheet(day, true);
  QVERIFY(daySheet.contains(
      QString("background-color: %1; color: #ffffff").arg(day.statusCritical.name())));
  QVERIFY(daySheet.contains("QToolTip"));

  const ThemeTokens dark = e2c::ui::theme::darkThemeTokens();
  QVERIFY(e2c::ui::theme::buildStyleSheet(dark, true)
              .contains(
                  QString("background-color: %1; color: #000000").arg(dark.statusCaution.name())));

  // System leaves surfaces such as tooltips to the platform.
  QVERIFY(!e2c::ui::theme::buildStyleSheet(tokensFor(ThemeId::System), false).contains("QToolTip"));
}

void WidgetStylingTests::darkAndDayCarryStructureFromTheirOwnTokens() {
  const QRegularExpression unresolvedRole("@[a-z]");
  for (const ThemeId theme : {ThemeId::Dark, ThemeId::Day}) {
    const ThemeTokens tokens = tokensFor(theme);
    const QString sheet = e2c::ui::theme::buildStyleSheet(tokens, true);
    QVERIFY(sheet.contains("QPushButton#addAssetButton"));
    QVERIFY(sheet.contains("QTabBar#topBarViews::tab"));
    QVERIFY(sheet.contains(tokens.accent.name()));
    const auto match = unresolvedRole.match(sheet);
    QVERIFY2(!match.hasMatch(), qPrintable(sheet.mid(match.capturedStart(), 32)));
  }
  // Each theme's structure is built from its own tokens only.
  QVERIFY(!e2c::ui::theme::structureStyleSheet(tokensFor(ThemeId::Day))
               .contains(e2c::ui::theme::darkThemeTokens().accent.name()));
}

void WidgetStylingTests::systemThemeLeavesStructureNative() {
  const QString sheet = e2c::ui::theme::buildStyleSheet(tokensFor(ThemeId::System), false);
  QVERIFY(!sheet.contains("QPushButton#addAssetButton"));
  QVERIFY(!sheet.contains("QGroupBox"));
}

void WidgetStylingTests::themedFontIsHeavierAndSystemRestoresIt() {
  e2c::ui::theme::applyTheme(ThemeId::System);
  const QFont nativeFont = QApplication::font();

  e2c::ui::theme::applyTheme(ThemeId::Dark);
  QCOMPARE(QApplication::font().family(), QString("Inter"));
  QCOMPARE(QApplication::font().weight(), QFont::Medium);

  e2c::ui::theme::applyTheme(ThemeId::System);
  QCOMPARE(QApplication::font().weight(), nativeFont.weight());
}

void WidgetStylingTests::controlPanelHintsShowWithoutAnAsset() {
  e2c::ui::panels::ControlPanel panel;
  auto* hint = panel.findChild<QLabel*>("controlPanelEmptyHint");
  QVERIFY(hint != nullptr);
  QVERIFY(!hint->isHidden());
  QCOMPARE(hint->text(), QString("Select an asset to see its commands."));
  auto* homeSummary = panel.findChild<QLabel*>("homePointSummaryLabel");
  QVERIFY(homeSummary != nullptr);
  QVERIFY(!homeSummary->text().contains("placeholder", Qt::CaseInsensitive));
}

QTEST_MAIN(WidgetStylingTests)

#include "WidgetStylingTests.moc"
