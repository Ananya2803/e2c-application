#include "../helpers/VoiceTestFakes.h"
#include "application/fleet/FleetService.h"
#include "ui/helpers/AssetDisplay.h"
#include "ui/models/FleetListModel.h"
#include "ui/widgets/AssetCardDelegate.h"

#include <QImage>
#include <QListView>
#include <QPainter>
#include <QTest>

using e2c::application::fleet::LinkState;
using e2c::ui::widgets::AssetCardDelegate;
namespace theme = e2c::ui::theme;
namespace helpers = e2c::ui::helpers;

class AssetCardDelegateTests : public QObject {
  Q_OBJECT

private slots:
  void colourIndexIsStableAndInRange();
  void statusColoursFollowTheirMeaning();
  void paintsLiveAndOfflineCards();
};

void AssetCardDelegateTests::colourIndexIsStableAndInRange() {
  for (const QString id : {"big_hexa", "small_hexa", "afib-01", ""}) {
    const int index = AssetCardDelegate::assetColorIndex(id);
    QVERIFY(index >= 0 && index < theme::kAssetColorCount);
    QCOMPARE(AssetCardDelegate::assetColorIndex(id), index);
  }
  QVERIFY(AssetCardDelegate::assetColorIndex("big_hexa") !=
          AssetCardDelegate::assetColorIndex("small_hexa"));
}

void AssetCardDelegateTests::statusColoursFollowTheirMeaning() {
  QCOMPARE(helpers::linkStateTone(LinkState::Live), theme::Tone::Nominal);
  QCOMPARE(helpers::linkStateTone(LinkState::Stale), theme::Tone::Caution);
  QCOMPARE(helpers::linkStateTone(LinkState::Lost), theme::Tone::Critical);
  QCOMPARE(helpers::linkStateTone(LinkState::Offline), theme::Tone::Offline);
  QCOMPARE(helpers::batteryTone(19.9), theme::Tone::Critical);
  QCOMPARE(helpers::batteryTone(20.0), theme::Tone::Caution);
  QCOMPARE(helpers::batteryTone(35.0), theme::Tone::Nominal);
}

void AssetCardDelegateTests::paintsLiveAndOfflineCards() {
  e2c::application::fleet::FleetService service;
  e2c::ui::models::FleetListModel model(&service);
  auto api = std::make_unique<e2c::testhelpers::FakeVehicleCommandApi>();
  e2c::application::vehicle::TelemetrySnapshot telemetry;
  telemetry.armed = true;
  telemetry.flightMode = "Guided";
  telemetry.remainingPercent = 64.0;
  api->telemetry = telemetry;
  service.addAsset({"big_hexa", "uav", 1, "TCP", "127.0.0.1", 50051, "big_hexa"}, std::move(api));
  service.addAsset({"AUV-BEL-01", "uuv", 6, "Serial", "COM3", 115200, "auv-bel-01"});

  QListView view;
  AssetCardDelegate delegate;
  QStyleOptionViewItem option;
  option.initFrom(&view);
  QImage canvas(280, AssetCardDelegate::kCardHeight * 2, QImage::Format_ARGB32);
  canvas.fill(Qt::transparent);
  QPainter painter(&canvas);
  for (int row = 0; row < model.rowCount(); ++row) {
    const QModelIndex index = model.index(row);
    QCOMPARE(delegate.sizeHint(option, index).height(), AssetCardDelegate::kCardHeight);
    option.rect =
        QRect(0, row * AssetCardDelegate::kCardHeight, 280, AssetCardDelegate::kCardHeight);
    delegate.paint(&painter, option, index);
  }
  painter.end();
  // Something was drawn in both card slots.
  QVERIFY(canvas.pixelColor(140, AssetCardDelegate::kCardHeight / 2).alpha() > 0);
  QVERIFY(canvas.pixelColor(140, AssetCardDelegate::kCardHeight * 3 / 2).alpha() > 0);
}

QTEST_MAIN(AssetCardDelegateTests)
#include "AssetCardDelegateTests.moc"
