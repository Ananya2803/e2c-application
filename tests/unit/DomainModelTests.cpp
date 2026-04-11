#include "application/vehicle/VehicleCommandApi.h"
#include "domain/assets/AssetTypes.h"
#include "domain/mission/MissionItem.h"
#include "domain/navigation/GeoPoint.h"

#include <QtTest/QtTest>

class DomainModelTests : public QObject {
  Q_OBJECT

private slots:
  void geoPointDefaultsToOrigin();
  void missionItemStartsAtSequenceZero();
  void commandResultDefaultsToRejectedWithEmptyMessage();
  void assetTypesExposeSharedCatalog();
};

void DomainModelTests::geoPointDefaultsToOrigin() {
  const e2c::domain::navigation::GeoPoint point;

  QCOMPARE(point.latitude, 0.0);
  QCOMPARE(point.longitude, 0.0);
  QCOMPARE(point.altitudeMeters, 0.0);
}

void DomainModelTests::missionItemStartsAtSequenceZero() {
  const e2c::domain::mission::MissionItem item;

  QCOMPARE(item.sequence, std::uint16_t{0});
  QCOMPARE(item.frame, 3U);
  QCOMPARE(item.command, 16U);
  QCOMPARE(item.current, false);
  QCOMPARE(item.autoContinue, true);
  QCOMPARE(item.param1, 0.0F);
  QCOMPARE(item.param2, 0.0F);
  QCOMPARE(item.param3, 0.0F);
  QCOMPARE(item.param4, 0.0F);
  QCOMPARE(item.latitudeDegE7, 0);
  QCOMPARE(item.longitudeDegE7, 0);
  QCOMPARE(item.altitudeMeters, 0.0F);
  QCOMPARE(item.missionType, 0U);
}

void DomainModelTests::commandResultDefaultsToRejectedWithEmptyMessage() {
  const e2c::application::vehicle::CommandResult result;

  QCOMPARE(result.accepted, false);
  QVERIFY(result.message.empty());
}

void DomainModelTests::assetTypesExposeSharedCatalog() {
  const auto& assetTypes = e2c::domain::assets::assetTypeDefinitions();
  const auto& defaultAssetType = e2c::domain::assets::defaultAssetTypeDefinition();

  QCOMPARE(assetTypes.size(), static_cast<std::size_t>(3));
  QCOMPARE(assetTypes.front().displayName, std::string("UAV"));
  QCOMPARE(assetTypes.at(1).displayName, std::string("USV"));
  QCOMPARE(assetTypes.at(2).displayName, std::string("UUV"));
  QCOMPARE(defaultAssetType.id, std::string("uav"));
  QCOMPARE(defaultAssetType.exampleCallsign, std::string("UAV-BRAVO-02"));
}

QTEST_APPLESS_MAIN(DomainModelTests)

#include "DomainModelTests.moc"
