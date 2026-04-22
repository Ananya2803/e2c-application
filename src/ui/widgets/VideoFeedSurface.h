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

signals:
  void playbackStateChanged(const QString& statusText, const QString& overlayText,
                            const QString& playbackUrl);

protected:
  void resizeEvent(QResizeEvent* event) override;

private:
  QString currentPlaybackUrl() const;
  void restartPlayback();
  bool tryNextPlaybackCandidate();
  void renderFrame();
  void updatePlaybackUi();

  QLabel* videoLabel_ = nullptr;
  QLabel* overlayLabel_ = nullptr;
  QProcess* ffmpegProcess_ = nullptr;
  QString streamUrl_;
  QStringList playbackCandidates_;
  int playbackIndex_ = 0;
  QByteArray frameBuffer_;
  QString stderrBuffer_;
  QImage latestFrame_;
  bool hasRenderedFrame_ = false;
  QString currentStatus_ = "OFFLINE";
  QString currentOverlay_;
};

} // namespace e2c::ui::widgets
