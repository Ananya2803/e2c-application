#include "ui/panels/TelemetryPanel.h"

#include <QLabel>
#include <QtTest/QtTest>

using e2c::application::vehicle::TelemetrySnapshot;
using e2c::ui::models::AssetLink;
using e2c::ui::panels::TelemetryPanel;

namespace {

AssetLink makeAsset(const QString& id, const QString& callsign) {
  AssetLink asset;
  asset.id = id;
  asset.callsign = callsign;
  return asset;
}

QString labelText(const TelemetryPanel& panel, const char* objectName) {
  const auto* label = panel.findChild<QLabel*>(QString::fromLatin1(objectName));
  return label != nullptr ? label->text() : QString("<missing label>");
}

} // namespace

class TelemetryPanelTests : public QObject {
  Q_OBJECT

private slots:
  void keepsLastKnownValueWhenFieldIsMissingFromNextSnapshot();
  void clearsValuesWhenSelectedAssetChanges();
  void keepsValuesWhenSameAssetIsReselected();
  void clearsValuesWhenSelectedAssetIsCleared();
};

void TelemetryPanelTests::keepsLastKnownValueWhenFieldIsMissingFromNextSnapshot() {
  TelemetryPanel panel;

  TelemetrySnapshot first;
  first.voltageVolts = 12.4;
  first.satellites = 9;
  panel.setTelemetry(first);
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("12.40 V"));
  QCOMPARE(labelText(panel, "telemetrySatellitesValue"), QString("9"));

  // A snapshot that omits voltage must not blank the operator's last-known reading.
  TelemetrySnapshot gap;
  gap.satellites = 10;
  panel.setTelemetry(gap);
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("12.40 V"));
  QCOMPARE(labelText(panel, "telemetrySatellitesValue"), QString("10"));
}

void TelemetryPanelTests::clearsValuesWhenSelectedAssetChanges() {
  TelemetryPanel panel;
  panel.setSelectedAsset(makeAsset("asset-a", "ALPHA"));

  TelemetrySnapshot alpha;
  alpha.voltageVolts = 12.4;
  panel.setTelemetry(alpha);
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("12.40 V"));

  // A different asset must never inherit the previous asset's readings.
  panel.setSelectedAsset(makeAsset("asset-b", "BRAVO"));
  panel.setTelemetry(TelemetrySnapshot{});
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("--"));
}

void TelemetryPanelTests::keepsValuesWhenSameAssetIsReselected() {
  TelemetryPanel panel;
  panel.setSelectedAsset(makeAsset("asset-a", "ALPHA"));

  TelemetrySnapshot alpha;
  alpha.voltageVolts = 12.4;
  panel.setTelemetry(alpha);

  // Editing the asset (e.g. its video feed) re-emits the same selection.
  auto edited = makeAsset("asset-a", "ALPHA");
  edited.videoStreamUrl = "srt://127.0.0.1:9000";
  panel.setSelectedAsset(edited);
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("12.40 V"));
}

void TelemetryPanelTests::clearsValuesWhenSelectedAssetIsCleared() {
  TelemetryPanel panel;
  panel.setSelectedAsset(makeAsset("asset-a", "ALPHA"));

  TelemetrySnapshot alpha;
  alpha.voltageVolts = 12.4;
  panel.setTelemetry(alpha);

  panel.clearSelectedAsset();
  QCOMPARE(labelText(panel, "telemetryVoltageValue"), QString("--"));
}

QTEST_MAIN(TelemetryPanelTests)

#include "TelemetryPanelTests.moc"
