#include "application/vehicle/VehicleCommandApi.h"
#include "domain/mission/MissionItem.h"
#include "domain/navigation/GeoPoint.h"

#include <QtTest/QtTest>

class DomainModelTests : public QObject {
  Q_OBJECT

private slots:
  void geoPointDefaultsToOrigin();
  void missionItemStartsAtSequenceZero();
  void commandResultDefaultsToRejectedWithEmptyMessage();
};

void DomainModelTests::geoPointDefaultsToOrigin() {
  const e2c::domain::navigation::GeoPoint point;

  QCOMPARE(point.latitude, 0.0);
  QCOMPARE(point.longitude, 0.0);
  QCOMPARE(point.altitudeMeters, 0.0);
}

void DomainModelTests::missionItemStartsAtSequenceZero() {
  const e2c::domain::mission::MissionItem item;

  QCOMPARE(item.sequence, 0);
}

void DomainModelTests::commandResultDefaultsToRejectedWithEmptyMessage() {
  const e2c::application::vehicle::CommandResult result;

  QCOMPARE(result.accepted, false);
  QVERIFY(result.message.empty());
}

QTEST_APPLESS_MAIN(DomainModelTests)

#include "DomainModelTests.moc"
