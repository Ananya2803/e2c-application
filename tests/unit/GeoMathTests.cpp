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
  void coordinatesInsideRangesAreValid();
  void coordinatesOutsideRangesAreInvalid();
  void nonFiniteCoordinatesAreInvalid();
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

void GeoMathTests::coordinatesInsideRangesAreValid() {
  QVERIFY(navigation::isValidGeoCoordinate(0.0, 0.0));
  QVERIFY(navigation::isValidGeoCoordinate(12.9716, 77.5946));
  QVERIFY(navigation::isValidGeoCoordinate(90.0, 180.0));
  QVERIFY(navigation::isValidGeoCoordinate(-90.0, -180.0));
}

void GeoMathTests::coordinatesOutsideRangesAreInvalid() {
  QVERIFY(!navigation::isValidGeoCoordinate(90.0001, 0.0));
  QVERIFY(!navigation::isValidGeoCoordinate(-90.0001, 0.0));
  QVERIFY(!navigation::isValidGeoCoordinate(0.0, 180.0001));
  QVERIFY(!navigation::isValidGeoCoordinate(0.0, -180.0001));
}

void GeoMathTests::nonFiniteCoordinatesAreInvalid() {
  constexpr double kNaN = std::numeric_limits<double>::quiet_NaN();
  constexpr double kInfinity = std::numeric_limits<double>::infinity();
  QVERIFY(!navigation::isValidGeoCoordinate(kNaN, 0.0));
  QVERIFY(!navigation::isValidGeoCoordinate(0.0, kNaN));
  QVERIFY(!navigation::isValidGeoCoordinate(kInfinity, 0.0));
  QVERIFY(!navigation::isValidGeoCoordinate(0.0, -kInfinity));
}

QTEST_MAIN(GeoMathTests)
#include "GeoMathTests.moc"
