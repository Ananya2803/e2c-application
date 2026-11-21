#include "ui/main_window/InitialWindowGeometry.h"

#include <QtTest/QtTest>

using e2c::ui::main_window::initialWindowPlacement;

namespace {

const QSize kPreferred(1600, 920);
const QSize kFrame(16, 40);

QRect frameRect(const e2c::ui::main_window::InitialWindowPlacement& placement) {
  return QRect(placement.framePosition, placement.clientSize + kFrame);
}

} // namespace

class InitialWindowGeometryTests : public QObject {
  Q_OBJECT

private slots:
  void largeScreenKeepsPreferredSizeCentred();
  void largeScreenWithOffsetOriginIsCentredOnThatScreen();
  void smallScreenOpensMaximisedAndFitsInside();
  void screenTooShortButWideEnoughStillFits();
  void invalidScreenFallsBackToPreferredSize();
};

void InitialWindowGeometryTests::largeScreenKeepsPreferredSizeCentred() {
  const QRect available(0, 0, 2560, 1400);
  const auto placement = initialWindowPlacement(available, kPreferred, kFrame);

  QVERIFY(!placement.maximized);
  QCOMPARE(placement.clientSize, kPreferred);
  QVERIFY(available.contains(frameRect(placement)));
  QCOMPARE(placement.framePosition, QPoint((2560 - 1616) / 2, (1400 - 960) / 2));
}

void InitialWindowGeometryTests::largeScreenWithOffsetOriginIsCentredOnThatScreen() {
  const QRect available(1920, 40, 1920, 1040);
  const auto placement = initialWindowPlacement(available, kPreferred, kFrame);

  QVERIFY(!placement.maximized);
  QCOMPARE(placement.clientSize, kPreferred);
  QVERIFY(available.contains(frameRect(placement)));
  QCOMPARE(frameRect(placement).center().x(), available.center().x());
}

void InitialWindowGeometryTests::smallScreenOpensMaximisedAndFitsInside() {
  // A 2560x1600 panel at 200% scaling, minus the taskbar.
  const QRect available(0, 0, 1280, 760);
  const auto placement = initialWindowPlacement(available, kPreferred, kFrame);

  QVERIFY(placement.maximized);
  QVERIFY(placement.clientSize.width() <= 1280 - kFrame.width());
  QVERIFY(placement.clientSize.height() <= 760 - kFrame.height());
  QVERIFY(available.contains(frameRect(placement)));
}

void InitialWindowGeometryTests::screenTooShortButWideEnoughStillFits() {
  // 1920x1080 at 125% scaling: wide enough for 1600, but not tall enough for 920 plus a frame.
  const QRect available(0, 0, 1536, 824);
  const auto placement = initialWindowPlacement(available, kPreferred, kFrame);

  QVERIFY(placement.maximized);
  QVERIFY(available.contains(frameRect(placement)));
}

void InitialWindowGeometryTests::invalidScreenFallsBackToPreferredSize() {
  const auto placement = initialWindowPlacement(QRect(), kPreferred, kFrame);

  QVERIFY(!placement.maximized);
  QCOMPARE(placement.clientSize, kPreferred);
}

QTEST_APPLESS_MAIN(InitialWindowGeometryTests)
#include "InitialWindowGeometryTests.moc"
