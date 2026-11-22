#include "ui/widgets/VideoFeedSurface.h"

#include <QDir>
#include <QProcess>
#include <QSignalSpy>
#include <QStringList>
#include <QTemporaryDir>
#include <QtTest/QtTest>

using e2c::ui::widgets::VideoFeedSurface;

class VideoFeedSurfaceTests : public QObject {
  Q_OBJECT

private slots:
  void failedRunAdvancesCandidateOnceAndRestartsOutsideSignalHandler();
};

namespace {

QStringList connectingUrls(const QSignalSpy& spy) {
  QStringList urls;
  for (const QList<QVariant>& emission : spy) {
    if (emission.at(0).toString() == "CONNECTING") {
      urls.append(emission.at(2).toString());
    }
  }
  return urls;
}

} // namespace

void VideoFeedSurfaceTests::failedRunAdvancesCandidateOnceAndRestartsOutsideSignalHandler() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());

  VideoFeedSurface surface;
  surface.setFfmpegProgramForTesting(QDir(tempDir.path()).filePath("missing-ffmpeg"));

  auto* process = surface.findChild<QProcess*>();
  QVERIFY(process != nullptr);

  QSignalSpy spy(&surface, &VideoFeedSurface::playbackStateChanged);
  int errorEmissions = 0;
  bool restartedInsideHandler = false;

  // Runs after the surface's own errorOccurred handler. Qt can report a failed run through both
  // errorOccurred and finished, so emit finished for the same run as well.
  connect(process, &QProcess::errorOccurred, this, [&](QProcess::ProcessError) {
    ++errorEmissions;
    if (connectingUrls(spy).size() != errorEmissions) {
      restartedInsideHandler = true;
    }
    emit process->finished(-1, QProcess::CrashExit);
  });

  const QString publishUrl = "srt://127.0.0.1:1?streamid=publish:feed";
  const QStringList expectedUrls = {publishUrl, "srt://127.0.0.1:1?streamid=read:feed",
                                    "srt://127.0.0.1:1?streamid=play:feed"};
  surface.setStreamUrl(publishUrl);

  QTRY_COMPARE(errorEmissions, expectedUrls.size());
  QVERIFY(!restartedInsideHandler);

  // Give any stray deferred restart a chance to run before checking the final state.
  QTest::qWait(50);
  QCOMPARE(connectingUrls(spy), expectedUrls);
  QCOMPARE(errorEmissions, expectedUrls.size());
  QCOMPARE(spy.last().at(0).toString(), QString("ERROR"));
  QCOMPARE(spy.last().at(2).toString(), expectedUrls.last());
  QCOMPARE(process->state(), QProcess::NotRunning);
}

QTEST_MAIN(VideoFeedSurfaceTests)
#include "VideoFeedSurfaceTests.moc"
