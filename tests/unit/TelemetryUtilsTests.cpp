#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtTest/QtTest>

class TelemetryUtilsTests : public QObject {
  Q_OBJECT

private slots:
  void telemetryStreamStartupStateTreatsZeroResultWithoutTelemetryAsPending();
  void telemetryStreamStartupStateTreatsTelemetryPayloadAsReady();
  void telemetryStreamStartupStateRejectsNonZeroResultCodes();
};

void TelemetryUtilsTests::telemetryStreamStartupStateTreatsZeroResultWithoutTelemetryAsPending() {
  const auto startupState = e2c::infrastructure::vehicle::telemetryStreamStartupState(false, 0);
  QCOMPARE(startupState,
           e2c::infrastructure::vehicle::TelemetryStreamStartupState::PendingFirstTelemetry);
}

void TelemetryUtilsTests::telemetryStreamStartupStateTreatsTelemetryPayloadAsReady() {
  const auto startupState = e2c::infrastructure::vehicle::telemetryStreamStartupState(true, 0);
  QCOMPARE(startupState, e2c::infrastructure::vehicle::TelemetryStreamStartupState::Ready);
}

void TelemetryUtilsTests::telemetryStreamStartupStateRejectsNonZeroResultCodes() {
  const auto startupState = e2c::infrastructure::vehicle::telemetryStreamStartupState(false, 7);
  QCOMPARE(startupState, e2c::infrastructure::vehicle::TelemetryStreamStartupState::Rejected);
}

QTEST_MAIN(TelemetryUtilsTests)
#include "TelemetryUtilsTests.moc"
