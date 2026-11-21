#include "ui/widgets/VideoFeedSurface.h"

#include <QByteArray>
#include <QFrame>
#include <QImage>
#include <QLabel>
#include <QLayout>
#include <QPainter>
#include <QPixmap>
#include <QProcess>
#include <QRegularExpression>
#include <QResizeEvent>
#include <QSignalBlocker>
#include <QStackedLayout>
#include <QStandardPaths>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <QtGlobal>

namespace e2c::ui::widgets {

namespace {

constexpr int kFeedFrameWidth = 640;
constexpr int kFeedFrameHeight = 360;
constexpr int kFeedFrameBytes = kFeedFrameWidth * kFeedFrameHeight * 3;
constexpr int kTargetPlaybackFps = 24;

QString framePipelineFilter() {
  return QString("fps=%1,scale=%2:%3:force_original_aspect_ratio=decrease,"
                 "pad=%2:%3:(ow-iw)/2:(oh-ih)/2:black")
      .arg(kTargetPlaybackFps)
      .arg(kFeedFrameWidth)
      .arg(kFeedFrameHeight);
}

QString firstMeaningfulErrorLine(const QString& stderrText) {
  const QStringList lines = stderrText.split('\n', Qt::SkipEmptyParts);
  for (auto it = lines.crbegin(); it != lines.crend(); ++it) {
    const QString line = it->trimmed();
    if (!line.isEmpty()) {
      return line;
    }
  }

  return QString();
}

QStringList candidatePlaybackUrls(const QString& configuredUrl) {
  QStringList candidates;
  const QString trimmedUrl = configuredUrl.trimmed();
  if (trimmedUrl.isEmpty()) {
    return candidates;
  }

  candidates.append(trimmedUrl);

  const QRegularExpression publishRegex(R"(([?&]streamid=)publish:)",
                                        QRegularExpression::CaseInsensitiveOption);
  if (!trimmedUrl.contains(publishRegex)) {
    return candidates;
  }

  const QString readUrl = QString(trimmedUrl).replace(publishRegex, "\\1read:");
  const QString playUrl = QString(trimmedUrl).replace(publishRegex, "\\1play:");

  if (!candidates.contains(readUrl)) {
    candidates.append(readUrl);
  }

  if (!candidates.contains(playUrl)) {
    candidates.append(playUrl);
  }

  return candidates;
}

} // namespace

VideoFeedSurface::VideoFeedSurface(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  auto* container = new QFrame(this);
  container->setFrameShape(QFrame::Box);
  container->setMinimumHeight(180);

  auto* stackedLayout = new QStackedLayout(container);
  stackedLayout->setContentsMargins(0, 0, 0, 0);
  stackedLayout->setStackingMode(QStackedLayout::StackAll);

  videoLabel_ = new QLabel(container);
  videoLabel_->setAlignment(Qt::AlignCenter);
  videoLabel_->setMinimumSize(220, 124);
  videoLabel_->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);

  overlayLabel_ = new QLabel(container);
  overlayLabel_->setAlignment(Qt::AlignCenter);
  overlayLabel_->setWordWrap(true);
  overlayLabel_->setMargin(16);
  overlayLabel_->setStyleSheet("background-color: rgba(0, 0, 0, 160); color: white;");

  stackedLayout->addWidget(videoLabel_);
  stackedLayout->addWidget(overlayLabel_);
  layout->addWidget(container);

  ffmpegProcess_ = new QProcess(this);
  ffmpegProcess_->setProcessChannelMode(QProcess::SeparateChannels);

  connect(ffmpegProcess_, &QProcess::readyReadStandardOutput, this, [this]() {
    frameBuffer_.append(ffmpegProcess_->readAllStandardOutput());
    const int completeFrameCount = frameBuffer_.size() / kFeedFrameBytes;
    if (completeFrameCount <= 0) {
      return;
    }

    const int newestFrameOffset = (completeFrameCount - 1) * kFeedFrameBytes;
    const QByteArray frameBytes = frameBuffer_.mid(newestFrameOffset, kFeedFrameBytes);
    const int trailingBytes = frameBuffer_.size() % kFeedFrameBytes;
    if (trailingBytes > 0) {
      frameBuffer_ = frameBuffer_.right(trailingBytes);
    } else {
      frameBuffer_.clear();
    }

    QImage frame(reinterpret_cast<const uchar*>(frameBytes.constData()), kFeedFrameWidth,
                 kFeedFrameHeight, QImage::Format_RGB888);
    latestFrame_ = frame.copy();
    renderFrame();
    hasRenderedFrame_ = true;
    currentStatus_ = "LIVE";
    currentOverlay_.clear();
    updatePlaybackUi();
  });

  connect(ffmpegProcess_, &QProcess::readyReadStandardError, this,
          [this]() { stderrBuffer_ += QString::fromUtf8(ffmpegProcess_->readAllStandardError()); });

  connect(ffmpegProcess_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError) {
    if (runFailureHandled_) {
      return;
    }

    const QString errorLine = firstMeaningfulErrorLine(stderrBuffer_);
    currentOverlay_ = errorLine.isEmpty() ? "ffmpeg could not start stream playback." : errorLine;
    currentStatus_ = "ERROR";
    handlePlaybackRunFailed();
  });

  connect(ffmpegProcess_, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this,
          [this](int, QProcess::ExitStatus) {
            if (runFailureHandled_) {
              return;
            }

            if (hasRenderedFrame_) {
              runFailureHandled_ = true;
              currentStatus_ = "ENDED";
              currentOverlay_ = "Stream ended";
              updatePlaybackUi();
              return;
            }

            const QString errorLine = firstMeaningfulErrorLine(stderrBuffer_);
            currentOverlay_ = errorLine.isEmpty() ? "No frames received from stream." : errorLine;
            currentStatus_ = "ERROR";
            handlePlaybackRunFailed();
          });

  renderFrame();
  updatePlaybackUi();
}

VideoFeedSurface::~VideoFeedSurface() {
  if (ffmpegProcess_ != nullptr && ffmpegProcess_->state() != QProcess::NotRunning) {
    ffmpegProcess_->blockSignals(true);
    ffmpegProcess_->kill();
    ffmpegProcess_->waitForFinished(1000);
  }
}

void VideoFeedSurface::setStreamUrl(const QString& streamUrl) {
  const QString trimmedStreamUrl = streamUrl.trimmed();
  if (streamUrl_ == trimmedStreamUrl) {
    return;
  }

  streamUrl_ = trimmedStreamUrl;
  playbackCandidates_ = candidatePlaybackUrls(streamUrl_);
  playbackIndex_ = 0;
  restartPlayback();
}

QString VideoFeedSurface::streamUrl() const {
  return streamUrl_;
}

void VideoFeedSurface::setFfmpegProgramForTesting(const QString& program) {
  ffmpegProgramOverride_ = program;
}

void VideoFeedSurface::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);
  renderFrame();
}

QString VideoFeedSurface::currentPlaybackUrl() const {
  return playbackCandidates_.value(playbackIndex_);
}

void VideoFeedSurface::restartPlayback() {
  frameBuffer_.clear();
  stderrBuffer_.clear();
  latestFrame_ = QImage();
  hasRenderedFrame_ = false;
  renderFrame();
  ++playbackRunId_;
  runFailureHandled_ = true;

  if (ffmpegProcess_ != nullptr && ffmpegProcess_->state() != QProcess::NotRunning) {
    // The process is being stopped on purpose: its errorOccurred/finished must not be treated as
    // a failed run of the next candidate.
    const QSignalBlocker blocker(ffmpegProcess_);
    ffmpegProcess_->kill();
    ffmpegProcess_->waitForFinished(1000);
  }

  if (playbackCandidates_.isEmpty()) {
    currentStatus_ = "OFFLINE";
    currentOverlay_ =
        streamUrl_.isEmpty() ? "No video feed configured." : "No playback URL configured.";
    updatePlaybackUi();
    return;
  }

  if (ffmpegProgramOverride_.isEmpty() &&
      (qEnvironmentVariableIsSet("E2C_DISABLE_VIDEO_PLAYBACK_IN_TESTS") ||
       qEnvironmentVariable("QT_QPA_PLATFORM") == "offscreen")) {
    currentStatus_ = "READY";
    currentOverlay_ = "Playback preview unavailable in tests.";
    updatePlaybackUi();
    return;
  }

  const QString ffmpegPath = ffmpegProgramOverride_.isEmpty()
                                 ? QStandardPaths::findExecutable("ffmpeg")
                                 : ffmpegProgramOverride_;
  if (ffmpegPath.isEmpty()) {
    currentStatus_ = "ERROR";
    currentOverlay_ = "ffmpeg was not found in PATH.";
    updatePlaybackUi();
    return;
  }

  currentStatus_ = "CONNECTING";
  currentOverlay_ = QString("Connecting to stream...\n%1").arg(currentPlaybackUrl());
  updatePlaybackUi();

  const QStringList arguments = {"-hide_banner",
                                 "-loglevel",
                                 "error",
                                 "-fflags",
                                 "nobuffer",
                                 "-flags",
                                 "low_delay",
                                 "-analyzeduration",
                                 "0",
                                 "-probesize",
                                 "32",
                                 "-i",
                                 currentPlaybackUrl(),
                                 "-an",
                                 "-vf",
                                 framePipelineFilter(),
                                 "-f",
                                 "rawvideo",
                                 "-pix_fmt",
                                 "rgb24",
                                 "pipe:1"};
  runFailureHandled_ = false;
  ffmpegProcess_->start(ffmpegPath, arguments);
}

void VideoFeedSurface::handlePlaybackRunFailed() {
  // Called from the QProcess errorOccurred/finished handlers. Each run may advance the candidate
  // at most once, and the restart is deferred: restartPlayback() kills and waits on the process,
  // which must not happen while that same process is still emitting a signal.
  runFailureHandled_ = true;
  if (playbackIndex_ + 1 >= playbackCandidates_.size()) {
    updatePlaybackUi();
    return;
  }

  ++playbackIndex_;
  const quint64 failedRunId = playbackRunId_;
  QTimer::singleShot(0, this, [this, failedRunId]() {
    if (playbackRunId_ == failedRunId) {
      restartPlayback();
    }
  });
}

void VideoFeedSurface::renderFrame() {
  if (videoLabel_ == nullptr) {
    return;
  }

  const QSize targetSize = videoLabel_->size().isEmpty()
                               ? QSize(kFeedFrameWidth / 2, kFeedFrameHeight / 2)
                               : videoLabel_->size();
  QPixmap pixmap(targetSize);
  pixmap.fill(Qt::black);

  if (!latestFrame_.isNull()) {
    const QPixmap framePixmap = QPixmap::fromImage(latestFrame_);
    const QPixmap scaledPixmap =
        framePixmap.scaled(targetSize, Qt::KeepAspectRatio, Qt::SmoothTransformation);
    pixmap = QPixmap(targetSize);
    pixmap.fill(Qt::black);

    QPainter painter(&pixmap);
    const QPoint topLeft((targetSize.width() - scaledPixmap.width()) / 2,
                         (targetSize.height() - scaledPixmap.height()) / 2);
    painter.drawPixmap(topLeft, scaledPixmap);
  }

  videoLabel_->setPixmap(pixmap);
}

void VideoFeedSurface::updatePlaybackUi() {
  if (overlayLabel_ != nullptr) {
    overlayLabel_->setText(currentOverlay_);
    overlayLabel_->setVisible(!currentOverlay_.isEmpty());
  }

  emit playbackStateChanged(currentStatus_, currentOverlay_, currentPlaybackUrl());
}

} // namespace e2c::ui::widgets
