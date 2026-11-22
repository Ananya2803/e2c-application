#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtTest/QtTest>

class TelemetryUtilsTests : public QObject {
  Q_OBJECT

private slots:
  void telemetryStreamStartupStateTreatsZeroResultWithoutTelemetryAsPending();
  void telemetryStreamStartupStateTreatsTelemetryPayloadAsReady();
  void telemetryStreamStartupStateRejectsNonZeroResultCodes();
  void telemetryStreamStartupStateRejectsUnsuccessfulResponses();
  void telemetryMethodFallbackTriesNextCandidateOnNonTerminalFailures();
  void telemetryMethodFallbackStopsOnTerminalStatuses();
  void telemetryHandshakeFailurePrefersErrorsOverUnimplemented();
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

void TelemetryUtilsTests::telemetryMethodFallbackTriesNextCandidateOnNonTerminalFailures() {
  // A transient or name-specific failure on one candidate must not hide a later
  // candidate the server does serve.
  const grpc::StatusCode retryable[] = {
      grpc::StatusCode::CANCELLED,
      grpc::StatusCode::UNKNOWN,
      grpc::StatusCode::INVALID_ARGUMENT,
      grpc::StatusCode::DEADLINE_EXCEEDED,
      grpc::StatusCode::NOT_FOUND,
      grpc::StatusCode::ALREADY_EXISTS,
      grpc::StatusCode::RESOURCE_EXHAUSTED,
      grpc::StatusCode::FAILED_PRECONDITION,
      grpc::StatusCode::ABORTED,
      grpc::StatusCode::OUT_OF_RANGE,
      grpc::StatusCode::UNIMPLEMENTED,
      grpc::StatusCode::INTERNAL,
      grpc::StatusCode::UNAVAILABLE,
      grpc::StatusCode::DATA_LOSS,
  };
  for (const auto code : retryable) {
    QVERIFY2(e2c::infrastructure::vehicle::shouldTryNextTelemetryMethodCandidate(code),
             qPrintable(QString("status code %1").arg(static_cast<int>(code))));
  }
}

void TelemetryUtilsTests::telemetryMethodFallbackStopsOnTerminalStatuses() {
  QVERIFY(
      !e2c::infrastructure::vehicle::shouldTryNextTelemetryMethodCandidate(grpc::StatusCode::OK));
  QVERIFY(!e2c::infrastructure::vehicle::shouldTryNextTelemetryMethodCandidate(
      grpc::StatusCode::UNAUTHENTICATED));
  QVERIFY(!e2c::infrastructure::vehicle::shouldTryNextTelemetryMethodCandidate(
      grpc::StatusCode::PERMISSION_DENIED));
}

void TelemetryUtilsTests::telemetryHandshakeFailurePrefersErrorsOverUnimplemented() {
  using e2c::infrastructure::vehicle::isMoreInformativeTelemetryHandshakeFailure;
  // UNAVAILABLE on the first candidate followed by UNIMPLEMENTED on the rest must
  // report UNAVAILABLE, not the last UNIMPLEMENTED.
  QVERIFY(isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode::UNAVAILABLE,
                                                     grpc::StatusCode::UNIMPLEMENTED));
  QVERIFY(!isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode::UNIMPLEMENTED,
                                                      grpc::StatusCode::UNAVAILABLE));
  // Ties keep the earlier failure.
  QVERIFY(!isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode::UNIMPLEMENTED,
                                                      grpc::StatusCode::UNIMPLEMENTED));
  QVERIFY(!isMoreInformativeTelemetryHandshakeFailure(grpc::StatusCode::INTERNAL,
                                                      grpc::StatusCode::UNAVAILABLE));
}

QTEST_MAIN(TelemetryUtilsTests)
#include "TelemetryUtilsTests.moc"
