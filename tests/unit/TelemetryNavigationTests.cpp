#include "application/vehicle/TelemetryNavigation.h"

#include <QtTest/QtTest>

using e2c::application::vehicle::TelemetrySnapshot;
using e2c::application::vehicle::vehicleAssertsValidHome;

class TelemetryNavigationTests : public QObject {
  Q_OBJECT

private slots:
  void homeIsAssertedWhenValidIsTrue();
  void homeIsNotAssertedWhenValidIsFalse();
  void homeIsNotAssertedWhenValidityIsUnknown();
};

namespace {

TelemetrySnapshot snapshotWithDefaultHome() {
  TelemetrySnapshot telemetry;
  telemetry.homeLatitudeDeg = 0.0;
  telemetry.homeLongitudeDeg = 0.0;
  return telemetry;
}

} // namespace

void TelemetryNavigationTests::homeIsAssertedWhenValidIsTrue() {
  auto telemetry = snapshotWithDefaultHome();
  telemetry.homeValid = true;
  QVERIFY(vehicleAssertsValidHome(telemetry));
}

void TelemetryNavigationTests::homeIsNotAssertedWhenValidIsFalse() {
  auto telemetry = snapshotWithDefaultHome();
  telemetry.homeValid = false;
  QVERIFY(!vehicleAssertsValidHome(telemetry));
}

void TelemetryNavigationTests::homeIsNotAssertedWhenValidityIsUnknown() {
  const auto telemetry = snapshotWithDefaultHome();
  QVERIFY(!telemetry.homeValid.has_value());
  QVERIFY(!vehicleAssertsValidHome(telemetry));
}

QTEST_MAIN(TelemetryNavigationTests)
#include "TelemetryNavigationTests.moc"
