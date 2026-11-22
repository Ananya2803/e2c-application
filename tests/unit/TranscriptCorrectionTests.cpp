#include "application/voice/TranscriptCorrection.h"

#include <QtTest/QtTest>

using e2c::application::voice::buildTranscriptionPrompt;
using e2c::application::voice::snapCallsigns;

class TranscriptCorrectionTests : public QObject {
  Q_OBJECT

private slots:
  void snapsCallsigns_data();
  void snapsCallsigns();
  void promptUsesRealCallsigns();
  void promptWithoutVehicles();
  void promptMentionsEveryCallsign();
};

void TranscriptCorrectionTests::snapsCallsigns_data() {
  QTest::addColumn<QStringList>("callsigns");
  QTest::addColumn<QString>("transcript");
  QTest::addColumn<QString>("expected");

  const QStringList fleet = {"FALCON-1", "FALCON-2", "KESTREL-12", "SEAHAWK-3"};

  QTest::newRow("already exact") << fleet << "FALCON-1, land." << "FALCON-1, land.";
  QTest::newRow("spaced digit") << fleet << "Falcon 1, land." << "FALCON-1, land.";
  QTest::newRow("glued digit") << fleet << "falcon1 land" << "FALCON-1 land";
  QTest::newRow("number word") << fleet << "Falcon two, return home."
                               << "FALCON-2, return home.";
  QTest::newRow("homophone won") << fleet << "Falcon won, take off." << "FALCON-1, take off.";
  QTest::newRow("homophone too") << fleet << "falcon too land" << "FALCON-2 land";
  QTest::newRow("misspelt word") << fleet << "Falkon 1, land." << "FALCON-1, land.";
  QTest::newRow("two edits on long word") << fleet << "Kastrol 12 hold"
                                          << "KESTREL-12 hold";
  QTest::newRow("teen number") << fleet << "kestrel twelve, land" << "KESTREL-12, land";
  QTest::newRow("digit by digit") << fleet << "kestrel one two, land" << "KESTREL-12, land";
  QTest::newRow("split word") << fleet << "Sea hawk 3, hold position."
                              << "SEAHAWK-3, hold position.";
  QTest::newRow("two callsigns") << fleet << "falcon one and falcon two, land"
                                 << "FALCON-1 and FALCON-2, land";
  QTest::newRow("to is not two") << fleet << "send falcon to the waypoint"
                                 << "send falcon to the waypoint";
  QTest::newRow("unknown number left alone") << fleet << "falcon nine, land"
                                             << "falcon nine, land";
  QTest::newRow("word without number left alone") << fleet << "falcon, land"
                                                  << "falcon, land";
  QTest::newRow("too far off") << fleet << "Balloon 1, land." << "Balloon 1, land.";
  QTest::newRow("altitude digits untouched") << fleet << "FALCON-1, take off to 20 meters."
                                             << "FALCON-1, take off to 20 meters.";
  QTest::newRow("longest wins") << QStringList{"FALCON-1", "FALCON-12"} << "falcon one two land"
                                << "FALCON-12 land";
  QTest::newRow("leading zero") << QStringList{"ALPHA-01"} << "alpha zero one, arm"
                                << "ALPHA-01, arm";
  QTest::newRow("leading zero spoken as one") << QStringList{"ALPHA-01"} << "alpha one, arm"
                                              << "ALPHA-01, arm";
  QTest::newRow("compound number") << QStringList{"EAGLE-21"} << "eagle twenty one, land"
                                   << "EAGLE-21, land";
  QTest::newRow("word-only callsign") << QStringList{"Kestrel"} << "kestral, land"
                                      << "Kestrel, land";
  QTest::newRow("short word must be exact") << QStringList{"BAT-1"} << "bad 1, land"
                                            << "bad 1, land";
  QTest::newRow("numeric callsign ignored") << QStringList{"42"} << "forty two" << "forty two";
  QTest::newRow("no callsigns") << QStringList{} << "falcon one land" << "falcon one land";
}

void TranscriptCorrectionTests::snapsCallsigns() {
  QFETCH(QStringList, callsigns);
  QFETCH(QString, transcript);
  QFETCH(QString, expected);
  QCOMPARE(snapCallsigns(transcript, callsigns), expected);
}

void TranscriptCorrectionTests::promptUsesRealCallsigns() {
  const QString prompt = buildTranscriptionPrompt({"FALCON-1", "SEAHAWK-3"});
  QVERIFY(prompt.startsWith("FALCON-1, arm and take off to 20 meters."));
  QVERIFY(prompt.contains("SEAHAWK-3, land."));
  QVERIFY(prompt.contains("Pause the mission."));
}

void TranscriptCorrectionTests::promptWithoutVehicles() {
  const QString prompt = buildTranscriptionPrompt({});
  QVERIFY(prompt.startsWith("Arm and take off to 20 meters. Land."));
  QVERIFY(!prompt.contains(", land."));
}

void TranscriptCorrectionTests::promptMentionsEveryCallsign() {
  QStringList callsigns;
  for (int i = 1; i <= 10; ++i) {
    callsigns << QString("UAV-%1").arg(i);
  }
  const QString prompt = buildTranscriptionPrompt(callsigns);
  for (const QString& callsign : callsigns) {
    QVERIFY2(prompt.contains(callsign + ","), qPrintable(callsign));
  }
}

QTEST_MAIN(TranscriptCorrectionTests)
#include "TranscriptCorrectionTests.moc"
