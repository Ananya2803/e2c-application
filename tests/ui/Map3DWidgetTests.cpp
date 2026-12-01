#include <QFile>
#include <QTest>

class Map3DWidgetTests : public QObject {
  Q_OBJECT

private slots:
  void pageIsBundledAndNeedsNoToken();
};

void Map3DWidgetTests::pageIsBundledAndNeedsNoToken() {
  QFile page(QStringLiteral(":/resources/map/map3d.html"));
  QVERIFY(page.open(QIODevice::ReadOnly));
  const QString html = QString::fromUtf8(page.readAll());
  QVERIFY(html.contains("maplibre-gl@"));
  QVERIFY(html.contains("window.e2c3d"));
  // The tilted view runs on free sources alone: no Cesium, no access-token placeholder.
  QVERIFY(!html.contains("Cesium", Qt::CaseInsensitive));
  QVERIFY(!html.contains("%E2C_"));
}

QTEST_MAIN(Map3DWidgetTests)
#include "Map3DWidgetTests.moc"
