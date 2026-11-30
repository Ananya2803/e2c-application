#include "ui/panels/SensorWorkspacePanel.h"

#include <QFile>
#include <QFileInfo>
#include <QFrame>
#include <QLabel>
#include <QTemporaryDir>
#include <QTest>

using e2c::ui::panels::SensorWorkspacePanel;

class SensorWorkspacePanelTests : public QObject {
  Q_OBJECT

private slots:
  void sensorsWithoutFeedShowNoSignal();
  void findFeedFileMatchesSensorIdOnly();
};

void SensorWorkspacePanelTests::sensorsWithoutFeedShowNoSignal() {
  QTemporaryDir emptyDir;
  QVERIFY(emptyDir.isValid());
  SensorWorkspacePanel panel(nullptr, emptyDir.path());

  for (const char* id : {"acoustic", "radar", "rf"}) {
    auto* tile = panel.findChild<QFrame*>(QString("sensorTile_%1").arg(id));
    QVERIFY2(tile != nullptr, id);
    auto* status = tile->findChild<QLabel*>("sensorStatusLabel");
    QVERIFY(status != nullptr);
    QCOMPARE(status->text(), QString("NO SIGNAL"));
  }
  auto* summary = panel.findChild<QLabel*>("sensorNetworkSummary");
  QVERIFY(summary != nullptr);
  QCOMPARE(summary->text(), QString("0 of 3 sensors online"));
}

void SensorWorkspacePanelTests::findFeedFileMatchesSensorIdOnly() {
  QTemporaryDir dir;
  QVERIFY(dir.isValid());
  for (const char* name : {"acoustic.mp4", "rf_old.mp4"}) {
    QFile file(dir.filePath(name));
    QVERIFY(file.open(QIODevice::WriteOnly));
  }

  QCOMPARE(SensorWorkspacePanel::findFeedFile(dir.path(), "acoustic"),
           QFileInfo(dir.filePath("acoustic.mp4")).absoluteFilePath());
  QVERIFY(SensorWorkspacePanel::findFeedFile(dir.path(), "rf").isEmpty());
  QVERIFY(SensorWorkspacePanel::findFeedFile(dir.path(), "radar").isEmpty());
}

QTEST_MAIN(SensorWorkspacePanelTests)
#include "SensorWorkspacePanelTests.moc"
