#include "domain/navigation/GeoMath.h"

#include <QtTest/QtTest>

#include <cmath>
#include <limits>

namespace navigation = e2c::domain::navigation;

class GeoMathTests : public QObject {
  Q_OBJECT

private slots:
  void inRangeValuesAreUnchanged();
  void outOfRangeLongitudeWraps();
  void largeMultiplesWrap();
  void nonFiniteIsLeftAlone();
};

void GeoMathTests::inRangeValuesAreUnchanged() {
  QCOMPARE(navigation::normalizedLongitudeDegrees(0.0), 0.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(77.5946), 77.5946);
  QCOMPARE(navigation::normalizedLongitudeDegrees(180.0), 180.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(-180.0), -180.0);
}

void GeoMathTests::outOfRangeLongitudeWraps() {
  QCOMPARE(navigation::normalizedLongitudeDegrees(181.0), -179.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(-181.0), 179.0);
  QVERIFY(qAbs(navigation::normalizedLongitudeDegrees(180.0001) - (-179.9999)) < 1e-9);
  QCOMPARE(navigation::normalizedLongitudeDegrees(360.0), 0.0);
}

void GeoMathTests::largeMultiplesWrap() {
  QCOMPARE(navigation::normalizedLongitudeDegrees(540.0), 180.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(-540.0), -180.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(360.0 * 5 + 10.0), 10.0);
  QCOMPARE(navigation::normalizedLongitudeDegrees(-360.0 * 5 - 10.0), -10.0);
}

void GeoMathTests::nonFiniteIsLeftAlone() {
  QVERIFY(
      std::isnan(navigation::normalizedLongitudeDegrees(std::numeric_limits<double>::quiet_NaN())));
  QVERIFY(
      std::isinf(navigation::normalizedLongitudeDegrees(std::numeric_limits<double>::infinity())));
}

QTEST_MAIN(GeoMathTests)
#include "GeoMathTests.moc"
