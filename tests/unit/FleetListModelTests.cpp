#include "application/fleet/FleetService.h"
#include "ui/models/FleetListModel.h"
#include "../helpers/VoiceTestFakes.h"

#include <QAbstractItemModelTester>
#include <QItemSelectionModel>
#include <QSignalSpy>
#include <QtTest/QtTest>

#include <chrono>
#include <memory>

using e2c::application::fleet::AssetLink;
using e2c::application::fleet::FleetService;
using e2c::application::fleet::LinkState;
using e2c::testhelpers::FakeVehicleCommandApi;
using e2c::ui::models::FleetListModel;

namespace {

AssetLink makeAsset(const QString& id, int sysId = 1) {
  AssetLink asset;
  asset.id = id;
  asset.callsign = id.toUpper();
  asset.assetTypeId = "uav";
  asset.sysId = sysId;
  asset.linkType = "TCP";
  asset.targetIp = "127.0.0.1";
  asset.port = 50050 + sysId;
  return asset;
}

QStringList callsigns(const FleetListModel& model) {
  QStringList values;
  for (int row = 0; row < model.rowCount(); ++row) {
    values.append(model.index(row).data(FleetListModel::CallsignRole).toString());
  }
  return values;
}

} // namespace

class FleetListModelTests : public QObject {
  Q_OBJECT

private slots:
  void listsAssetsNewestFirst();
  void exposesAssetLinkRoles();
  void exposesTelemetryRoles();
  void telemetryRolesAreEmptyWithoutTelemetry();
  void removedRowStillAnswersWhileBeingRemoved();
  void assetChangeAndRefreshEmitScopedDataChanged();
  void sharedSelectionReportsSelectedAsset();
};

void FleetListModelTests::listsAssetsNewestFirst() {
  FleetService service;
  service.addAsset(makeAsset("alpha", 1));
  FleetListModel model(&service);
  QAbstractItemModelTester tester(&model, QAbstractItemModelTester::FailureReportingMode::QtTest);
  QSignalSpy insertedSpy(&model, &QAbstractItemModel::rowsInserted);

  service.addAsset(makeAsset("bravo", 2));
  service.addAsset(makeAsset("charlie", 3));

  QCOMPARE(callsigns(model), (QStringList{"CHARLIE", "BRAVO", "ALPHA"}));
  QCOMPARE(insertedSpy.count(), 2);
  QCOMPARE(insertedSpy.at(0).at(1).toInt(), 0);
  QCOMPARE(model.rowForAssetId("alpha"), 2);
  QCOMPARE(model.indexForAssetId("bravo").row(), 1);
  QVERIFY(!model.indexForAssetId("missing").isValid());

  service.removeAsset(makeAsset("bravo", 2));
  QCOMPARE(callsigns(model), (QStringList{"CHARLIE", "ALPHA"}));

  // Pending connections only appear once they complete.
  service.beginConnection(makeAsset("delta", 4), std::make_unique<FakeVehicleCommandApi>());
  QCOMPARE(model.rowCount(), 2);
  service.completeConnection("delta");
  QCOMPARE(callsigns(model), (QStringList{"DELTA", "CHARLIE", "ALPHA"}));
}

void FleetListModelTests::exposesAssetLinkRoles() {
  FleetService service;
  FleetListModel model(&service);
  auto asset = makeAsset("alpha", 4);
  asset.assetTypeId = "usv";
  asset.videoStreamUrl = "srt://relay:9000";
  service.addAsset(asset);

  const auto index = model.index(0);
  QCOMPARE(index.data(Qt::DisplayRole).toString(), QString("ALPHA"));
  QCOMPARE(index.data(FleetListModel::AssetIdRole).toString(), QString("alpha"));
  QCOMPARE(index.data(FleetListModel::CallsignRole).toString(), QString("ALPHA"));
  QCOMPARE(index.data(FleetListModel::AssetTypeRole).toString(), QString("usv"));
  QCOMPARE(index.data(FleetListModel::AssetLinkRole).value<AssetLink>().sysId, 4);
  QCOMPARE(index.data(Qt::ToolTipRole).toString(),
           QString("USV | TCP | SysID 4 | 127.0.0.1:50054 | Stream srt://relay:9000"));
  QCOMPARE(index.data(FleetListModel::LinkStateRole).value<LinkState>(), LinkState::Offline);

  auto managed = makeAsset("bravo", 5);
  managed.managedPlatform = true;
  managed.platformId = "ardupilot-sitl";
  service.addAsset(managed);
  QCOMPARE(model.index(0).data(Qt::DisplayRole).toString(), QString("BRAVO  [Managed]"));
  QVERIFY(model.index(0)
              .data(Qt::ToolTipRole)
              .toString()
              .endsWith(" | Managed platform ardupilot-sitl"));

  const auto roles = model.roleNames();
  for (const auto& name : {"callsign", "assetType", "linkState", "armed", "flightMode",
                           "batteryPercent", "satellites", "relativeAltitude", "lastUpdateAgeMs"}) {
    QVERIFY2(roles.values().contains(QByteArray(name)), name);
  }
}

void FleetListModelTests::exposesTelemetryRoles() {
  auto now = FleetService::Clock::time_point(std::chrono::hours(1));
  FleetService service([&now]() { return now; });
  FleetListModel model(&service);

  auto api = std::make_unique<FakeVehicleCommandApi>();
  e2c::application::vehicle::TelemetrySnapshot telemetry;
  telemetry.armed = true;
  telemetry.flightMode = "GUIDED";
  telemetry.remainingPercent = 76.5;
  telemetry.satellites = 12;
  telemetry.relativeAltitudeMeters = 42.0;
  telemetry.receivedAt = now - std::chrono::milliseconds(1500);
  api->telemetry = telemetry;
  service.addAsset(makeAsset("alpha"), std::move(api));

  const auto index = model.index(0);
  QCOMPARE(index.data(FleetListModel::LinkStateRole).value<LinkState>(), LinkState::Live);
  QCOMPARE(index.data(FleetListModel::ArmedRole).toBool(), true);
  QCOMPARE(index.data(FleetListModel::FlightModeRole).toString(), QString("GUIDED"));
  QCOMPARE(index.data(FleetListModel::BatteryPercentRole).toDouble(), 76.5);
  QCOMPARE(index.data(FleetListModel::SatellitesRole).toInt(), 12);
  QCOMPARE(index.data(FleetListModel::RelativeAltitudeRole).toDouble(), 42.0);
  QCOMPARE(index.data(FleetListModel::LastUpdateAgeRole).toLongLong(), qint64{1500});

  now += std::chrono::seconds(2);
  QCOMPARE(index.data(FleetListModel::LastUpdateAgeRole).toLongLong(), qint64{3500});
}

void FleetListModelTests::telemetryRolesAreEmptyWithoutTelemetry() {
  FleetService service;
  FleetListModel model(&service);
  service.addAsset(makeAsset("udp", 1));
  service.addAsset(makeAsset("silent", 2), std::make_unique<FakeVehicleCommandApi>());

  for (int row = 0; row < model.rowCount(); ++row) {
    const auto index = model.index(row);
    for (const int role :
         {FleetListModel::ArmedRole, FleetListModel::FlightModeRole,
          FleetListModel::BatteryPercentRole, FleetListModel::SatellitesRole,
          FleetListModel::RelativeAltitudeRole, FleetListModel::LastUpdateAgeRole}) {
      QVERIFY(!index.data(role).isValid());
    }
  }
}

void FleetListModelTests::removedRowStillAnswersWhileBeingRemoved() {
  FleetService service;
  FleetListModel model(&service);
  service.addAsset(makeAsset("alpha", 1));
  service.addAsset(makeAsset("bravo", 2));

  QString removedId;
  bool removingDuringSignal = false;
  connect(&model, &QAbstractItemModel::rowsAboutToBeRemoved, this,
          [&](const QModelIndex&, int first, int) {
            removedId = model.index(first).data(FleetListModel::AssetIdRole).toString();
            removingDuringSignal = model.isRemovingRows();
          });

  service.removeAsset(makeAsset("alpha", 1));

  QCOMPARE(removedId, QString("alpha"));
  QVERIFY(removingDuringSignal);
  QVERIFY(!model.isRemovingRows());
  QCOMPARE(callsigns(model), QStringList{"BRAVO"});
}

void FleetListModelTests::assetChangeAndRefreshEmitScopedDataChanged() {
  FleetService service;
  FleetListModel model(&service);
  service.addAsset(makeAsset("alpha", 1));
  service.addAsset(makeAsset("bravo", 2));
  QSignalSpy dataSpy(&model, &QAbstractItemModel::dataChanged);

  service.updateVideoStream("alpha", "srt://relay:9000");
  QCOMPARE(dataSpy.count(), 1);
  QCOMPARE(dataSpy.at(0).at(0).toModelIndex().row(), 1);
  QCOMPARE(dataSpy.at(0).at(1).toModelIndex().row(), 1);
  const auto linkRoles = dataSpy.at(0).at(2).value<QList<int>>();
  QVERIFY(linkRoles.contains(FleetListModel::AssetLinkRole));
  QVERIFY(!linkRoles.contains(FleetListModel::BatteryPercentRole));
  QCOMPARE(model.index(1).data(FleetListModel::AssetLinkRole).value<AssetLink>().videoStreamUrl,
           QString("srt://relay:9000"));

  // A telemetry refresh touches every row, but only the telemetry roles.
  dataSpy.clear();
  service.refresh();
  QCOMPARE(dataSpy.count(), 1);
  QCOMPARE(dataSpy.at(0).at(0).toModelIndex().row(), 0);
  QCOMPARE(dataSpy.at(0).at(1).toModelIndex().row(), 1);
  const auto telemetryRoles = dataSpy.at(0).at(2).value<QList<int>>();
  QVERIFY(telemetryRoles.contains(FleetListModel::BatteryPercentRole));
  QVERIFY(!telemetryRoles.contains(FleetListModel::AssetLinkRole));
}

void FleetListModelTests::sharedSelectionReportsSelectedAsset() {
  FleetService service;
  FleetListModel model(&service);
  QItemSelectionModel selection(&model);
  service.addAsset(makeAsset("alpha", 1));
  service.addAsset(makeAsset("bravo", 2));

  QVERIFY(!e2c::ui::models::selectedFleetAsset(&selection).has_value());
  QVERIFY(!e2c::ui::models::selectedFleetAsset(nullptr).has_value());

  selection.select(model.indexForAssetId("alpha"), QItemSelectionModel::ClearAndSelect);
  QCOMPARE(e2c::ui::models::selectedFleetAsset(&selection)->id, QString("alpha"));

  // The selection follows its asset when newer assets push it down the list.
  service.addAsset(makeAsset("charlie", 3));
  QCOMPARE(e2c::ui::models::selectedFleetAsset(&selection)->id, QString("alpha"));

  service.removeAsset(makeAsset("alpha", 1));
  QVERIFY(!e2c::ui::models::selectedFleetAsset(&selection).has_value());
}

QTEST_GUILESS_MAIN(FleetListModelTests)
#include "FleetListModelTests.moc"
