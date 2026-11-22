#include "ui/panels/TelemetryPanel.h"
#include "ui/widgets/AttitudeIndicator.h"

#include <QImage>
#include <QLabel>
#include <QtTest/QtTest>

#include <limits>
#include <utility>

using e2c::application::vehicle::TelemetrySnapshot;
using e2c::ui::panels::TelemetryPanel;
using e2c::ui::widgets::AttitudeIndicator;

namespace {

constexpr int kIndicatorWidth = 300;
constexpr int kIndicatorHeight = 340;
bool isSkyPixel(QRgb pixel) {
  return qBlue(pixel) > qRed(pixel) + 30 && qBlue(pixel) > qGreen(pixel);
}

bool isGroundPixel(QRgb pixel) {
  return qGreen(pixel) > qBlue(pixel) + 20 && qGreen(pixel) > qRed(pixel);
}

QImage renderIndicator(AttitudeIndicator& indicator) {
  // The checks classify pixels by color. On Linux, FreeType draws text with subpixel (LCD)
  // antialiasing, whose blue/green colour fringes on the labels would read as sky/ground, so
  // render text with grayscale antialiasing. Every font the indicator paints derives from this.
  QFont font = indicator.font();
  font.setStyleStrategy(QFont::NoSubpixelAntialias);
  indicator.setFont(font);
  indicator.resize(kIndicatorWidth, kIndicatorHeight);
  return indicator.grab().toImage();
}

int countPixels(const QImage& image, bool (*predicate)(QRgb)) {
  int matches = 0;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      if (predicate(image.pixel(x, y))) {
        ++matches;
      }
    }
  }
  return matches;
}

// Topmost and bottommost image rows holding a pixel the predicate accepts.
std::pair<int, int> rowSpan(const QImage& image, bool (*predicate)(QRgb)) {
  int firstRow = -1;
  int lastRow = -1;
  for (int y = 0; y < image.height(); ++y) {
    for (int x = 0; x < image.width(); ++x) {
      if (!predicate(image.pixel(x, y))) {
        continue;
      }
      if (firstRow < 0) {
        firstRow = y;
      }
      lastRow = y;
      break;
    }
  }
  return {firstRow, lastRow};
}

} // namespace

class AttitudeIndicatorTests : public QObject {
  Q_OBJECT

private slots:
  void startsWithoutAttitude();
  void storesAndClearsAttitude();
  void ignoresNonFiniteAttitude();
  void levelAttitudePaintsSkyOverGround();
  void nosePitchedUpFillsTheBallWithSky();
  void rolledRightShowsMoreGroundOnTheRight();
  void telemetryPanelFeedsTheIndicator();
  void telemetryPanelFallsBackToHeadingForYaw();
  void telemetryPanelClearsTheIndicator();
};

void AttitudeIndicatorTests::startsWithoutAttitude() {
  AttitudeIndicator indicator;

  QVERIFY(!indicator.hasAttitude());
  QVERIFY(!indicator.rollDeg().has_value());
  QVERIFY(!indicator.pitchDeg().has_value());
  QVERIFY(!indicator.yawDeg().has_value());

  const QImage rendered = renderIndicator(indicator);
  QCOMPARE(countPixels(rendered, isSkyPixel), 0);
  QCOMPARE(countPixels(rendered, isGroundPixel), 0);
}

void AttitudeIndicatorTests::storesAndClearsAttitude() {
  AttitudeIndicator indicator;

  indicator.setAttitude(-12.5, 4.25, 187.0);
  QVERIFY(indicator.hasAttitude());
  QCOMPARE(*indicator.rollDeg(), -12.5);
  QCOMPARE(*indicator.pitchDeg(), 4.25);
  QCOMPARE(*indicator.yawDeg(), 187.0);

  indicator.setAttitude(std::nullopt, 4.25, std::nullopt);
  QVERIFY(indicator.hasAttitude());
  QVERIFY(!indicator.rollDeg().has_value());
  QVERIFY(!indicator.yawDeg().has_value());

  indicator.clearAttitude();
  QVERIFY(!indicator.hasAttitude());
}

void AttitudeIndicatorTests::ignoresNonFiniteAttitude() {
  AttitudeIndicator indicator;

  indicator.setAttitude(std::numeric_limits<double>::quiet_NaN(),
                        std::numeric_limits<double>::infinity(),
                        std::numeric_limits<double>::quiet_NaN());
  QVERIFY(!indicator.hasAttitude());
  QVERIFY(!indicator.rollDeg().has_value());
  QVERIFY(!indicator.pitchDeg().has_value());
  QVERIFY(!indicator.yawDeg().has_value());

  indicator.setAttitude(0.0, 0.0, 90.0);
  QVERIFY(indicator.hasAttitude());
  QCOMPARE(*indicator.rollDeg(), 0.0);
  QCOMPARE(*indicator.pitchDeg(), 0.0);
  QCOMPARE(*indicator.yawDeg(), 90.0);

  // A NaN sample must not poison the eased display angles for later samples.
  const QImage rendered = renderIndicator(indicator);
  QVERIFY(countPixels(rendered, isSkyPixel) > 1000);
  QVERIFY(countPixels(rendered, isGroundPixel) > 1000);
}

void AttitudeIndicatorTests::levelAttitudePaintsSkyOverGround() {
  AttitudeIndicator indicator;
  indicator.setAttitude(0.0, 0.0, 0.0);

  const QImage rendered = renderIndicator(indicator);
  const auto sky = rowSpan(rendered, isSkyPixel);
  const auto ground = rowSpan(rendered, isGroundPixel);

  QVERIFY(countPixels(rendered, isSkyPixel) > 1000);
  QVERIFY(countPixels(rendered, isGroundPixel) > 1000);
  // The horizon is level, so every sky row sits above every ground row.
  QVERIFY(sky.first >= 0);
  QVERIFY(ground.first >= 0);
  QVERIFY(sky.second < ground.first);
}

void AttitudeIndicatorTests::nosePitchedUpFillsTheBallWithSky() {
  AttitudeIndicator indicator;
  indicator.setAttitude(0.0, 89.0, 0.0);

  const QImage rendered = renderIndicator(indicator);

  QVERIFY(countPixels(rendered, isSkyPixel) > 1000);
  QCOMPARE(countPixels(rendered, isGroundPixel), 0);
}

void AttitudeIndicatorTests::rolledRightShowsMoreGroundOnTheRight() {
  AttitudeIndicator indicator;
  indicator.setAttitude(30.0, 0.0, 0.0);

  const QImage rendered = renderIndicator(indicator);
  const auto ground = rowSpan(rendered, isGroundPixel);
  QVERIFY(ground.first >= 0);

  // Banking right dips the right side of the view toward the ground, so the
  // ball shows more ground on the right than on the left.
  int groundLeft = 0;
  int groundRight = 0;
  for (int y = ground.first; y <= ground.second; ++y) {
    for (int x = 0; x < rendered.width(); ++x) {
      if (!isGroundPixel(rendered.pixel(x, y))) {
        continue;
      }
      if (x < rendered.width() / 2) {
        ++groundLeft;
      } else {
        ++groundRight;
      }
    }
  }

  QVERIFY(groundLeft > 0);
  QVERIFY(groundRight > groundLeft);
}

void AttitudeIndicatorTests::telemetryPanelFeedsTheIndicator() {
  TelemetryPanel panel;
  auto* indicator = panel.findChild<AttitudeIndicator*>("telemetryAttitudeIndicator");
  auto* statusLabel = panel.findChild<QLabel*>("telemetryPfdStatus");
  QVERIFY(indicator != nullptr);
  QVERIFY(statusLabel != nullptr);
  QCOMPARE(statusLabel->text(), QString("NO DATA"));

  TelemetrySnapshot telemetry;
  telemetry.rollDeg = -3.5;
  telemetry.pitchDeg = 7.25;
  telemetry.yawDeg = 62.0;
  panel.setTelemetry(telemetry);

  QCOMPARE(*indicator->rollDeg(), -3.5);
  QCOMPARE(*indicator->pitchDeg(), 7.25);
  QCOMPARE(*indicator->yawDeg(), 62.0);
  QCOMPARE(statusLabel->text(), QString("LIVE"));
}

void AttitudeIndicatorTests::telemetryPanelFallsBackToHeadingForYaw() {
  TelemetryPanel panel;
  auto* indicator = panel.findChild<AttitudeIndicator*>("telemetryAttitudeIndicator");
  QVERIFY(indicator != nullptr);

  TelemetrySnapshot telemetry;
  telemetry.rollDeg = 1.0;
  telemetry.headingDeg = 145.0;
  panel.setTelemetry(telemetry);

  QCOMPARE(*indicator->yawDeg(), 145.0);
}

void AttitudeIndicatorTests::telemetryPanelClearsTheIndicator() {
  TelemetryPanel panel;
  auto* indicator = panel.findChild<AttitudeIndicator*>("telemetryAttitudeIndicator");
  auto* statusLabel = panel.findChild<QLabel*>("telemetryPfdStatus");
  QVERIFY(indicator != nullptr);
  QVERIFY(statusLabel != nullptr);

  TelemetrySnapshot telemetry;
  telemetry.rollDeg = 2.0;
  telemetry.pitchDeg = 2.0;
  telemetry.yawDeg = 2.0;
  panel.setTelemetry(telemetry);
  QVERIFY(indicator->hasAttitude());

  panel.clearTelemetry();
  QVERIFY(!indicator->hasAttitude());
  QCOMPARE(statusLabel->text(), QString("NO DATA"));
}

QTEST_MAIN(AttitudeIndicatorTests)

#include "AttitudeIndicatorTests.moc"
