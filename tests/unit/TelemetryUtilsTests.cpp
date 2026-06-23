#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtTest/QtTest>

class TelemetryUtilsTests : public QObject {
  Q_OBJECT

private slots:
  void telemetryStreamStartupStateTreatsZeroResultWithoutTelemetryAsPending();
  void telemetryStreamStartupStateTreatsTelemetryPayloadAsReady();
  void telemetryStreamStartupStateRejectsNonZeroResultCodes();
  void telemetryStreamStartupStateRejectsUnsuccessfulResponses();
};

void TelemetryUtilsTests::telemetryStreamStartupStateTreatsZeroResultWithoutTelemetryAsPending() {
  const auto startupState =
      e2c::infrastructure::vehicle::telemetryStreamStartupState(true, false, 0);
  QCOMPARE(startupState,
           e2c::infrastructure::vehicle::TelemetryStreamStartupState::PendingFirstTelemetry);
}

void TelemetryUtilsTests::telemetryStreamStartupStateTreatsTelemetryPayloadAsReady() {
  const auto startupState =
      e2c::infrastructure::vehicle::telemetryStreamStartupState(true, true, 0);
  QCOMPARE(startupState, e2c::infrastructure::vehicle::TelemetryStreamStartupState::Ready);
}

void TelemetryUtilsTests::telemetryStreamStartupStateRejectsNonZeroResultCodes() {
  const auto startupState =
      e2c::infrastructure::vehicle::telemetryStreamStartupState(true, false, 7);
  QCOMPARE(startupState, e2c::infrastructure::vehicle::TelemetryStreamStartupState::Rejected);
}

void TelemetryUtilsTests::telemetryStreamStartupStateRejectsUnsuccessfulResponses() {
  // A {success=false, result_code=0} frame (with or without telemetry) is a
  // rejection and must never be treated as pending/ready.
  QCOMPARE(e2c::infrastructure::vehicle::telemetryStreamStartupState(false, false, 0),
           e2c::infrastructure::vehicle::TelemetryStreamStartupState::Rejected);
  QCOMPARE(e2c::infrastructure::vehicle::telemetryStreamStartupState(false, true, 0),
           e2c::infrastructure::vehicle::TelemetryStreamStartupState::Rejected);
}

QTEST_MAIN(TelemetryUtilsTests)
#include "TelemetryUtilsTests.moc"
