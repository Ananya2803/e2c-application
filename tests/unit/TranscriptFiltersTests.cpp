#include "infrastructure/voice/TranscriptFilters.h"

#include <QtTest/QtTest>

using e2c::infrastructure::voice::cleanWhisperTranscript;

class TranscriptFiltersTests : public QObject {
  Q_OBJECT

private slots:
  void cleansTranscript_data();
  void cleansTranscript();
  void dropsPromptEcho();
  void keepsCommandThatMatchesOnePromptSentence();
};

void TranscriptFiltersTests::cleansTranscript_data() {
  QTest::addColumn<QString>("raw");
  QTest::addColumn<QString>("expected");

  QTest::newRow("plain command") << "FALCON-1, land." << "FALCON-1, land.";
  QTest::newRow("annotation only") << "[BLANK_AUDIO]" << "";
  QTest::newRow("annotation with punctuation") << " [BLANK_AUDIO]. " << "";
  QTest::newRow("inline annotations") << "(wind blowing) FALCON-1, land. *cough*"
                                      << "FALCON-1, land.";
  QTest::newRow("music notes") << "♪ ♪" << "";
  QTest::newRow("filler") << "Thank you." << "";
  QTest::newRow("filler lowercase") << " thanks for watching! " << "";
  QTest::newRow("lone you") << "you" << "";
  QTest::newRow("filler inside real command kept") << "Thank you, FALCON-1, land."
                                                   << "Thank you, FALCON-1, land.";
  QTest::newRow("word loop") << "Land land land land land." << "land.";
  QTest::newRow("phrase loop") << "Return home. Return home. Return home. Return home."
                               << "Return home.";
  QTest::newRow("loop after real words") << "FALCON-1, hold position, hold position, hold "
                                            "position, hold position."
                                         << "FALCON-1, hold position.";
  QTest::newRow("double word kept") << "Land, land." << "Land, land.";
  QTest::newRow("digit run kept") << "Falcon one one one, land." << "Falcon one one one, land.";
}

void TranscriptFiltersTests::cleansTranscript() {
  QFETCH(QString, raw);
  QFETCH(QString, expected);
  QCOMPARE(cleanWhisperTranscript(raw), expected);
}

void TranscriptFiltersTests::dropsPromptEcho() {
  const QString prompt = "FALCON-1, arm and take off to 20 meters. FALCON-1, land. FALCON-1, "
                         "return home. FALCON-1, hold position. Pause the mission.";
  QCOMPARE(cleanWhisperTranscript("FALCON-1, arm and take off to 20 meters. FALCON-1, land. "
                                  "FALCON-1, return home.",
                                  prompt),
           QString());
}

void TranscriptFiltersTests::keepsCommandThatMatchesOnePromptSentence() {
  const QString prompt = "FALCON-1, arm and take off to 20 meters. FALCON-1, land.";
  QCOMPARE(cleanWhisperTranscript("FALCON-1, arm and take off to 20 meters.", prompt),
           QString("FALCON-1, arm and take off to 20 meters."));
}

QTEST_MAIN(TranscriptFiltersTests)
#include "TranscriptFiltersTests.moc"
