#pragma once

#include <QImage>
#include <QString>
#include <QStringList>
#include <QWidget>

class QLabel;
class QProcess;
class QResizeEvent;

namespace e2c::ui::widgets {

class VideoFeedSurface : public QWidget {
  Q_OBJECT

public:
  explicit VideoFeedSurface(QWidget* parent = nullptr);
  ~VideoFeedSurface() override;

  void setStreamUrl(const QString& streamUrl);
  QString streamUrl() const;

  // Overrides the PATH lookup of ffmpeg. When set, playback is attempted even in test
  // environments where it is otherwise skipped, so tests can drive the restart logic.
  void setFfmpegProgramForTesting(const QString& program);

signals:
  void playbackStateChanged(const QString& statusText, const QString& overlayText,
                            const QString& playbackUrl);

protected:
  void resizeEvent(QResizeEvent* event) override;

private:
  QString currentPlaybackUrl() const;
  void restartPlayback();
  void handlePlaybackRunFailed();
  void renderFrame();
  void updatePlaybackUi();

  QLabel* videoLabel_ = nullptr;
  QLabel* overlayLabel_ = nullptr;
  QProcess* ffmpegProcess_ = nullptr;
  QString streamUrl_;
  QStringList playbackCandidates_;
  int playbackIndex_ = 0;
  QString ffmpegProgramOverride_;
  // Bumped on every restart so a deferred restart scheduled for an older run is dropped.
  quint64 playbackRunId_ = 0;
  // Set once the current ffmpeg run's failure has been handled; errorOccurred and finished can
  // both fire for the same run, and only the first may advance the playback candidate.
  bool runFailureHandled_ = true;
  QByteArray frameBuffer_;
  QString stderrBuffer_;
  QImage latestFrame_;
  bool hasRenderedFrame_ = false;
  QString currentStatus_ = "OFFLINE";
  QString currentOverlay_;
};

} // namespace e2c::ui::widgets
