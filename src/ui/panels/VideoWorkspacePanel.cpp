#include "ui/panels/VideoWorkspacePanel.h"

#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QByteArray>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QImage>
#include <QLabel>
#include <QLayoutItem>
#include <QPixmap>
#include <QProcess>
#include <QRegularExpression>
#include <QStringList>
#include <QStackedLayout>
#include <QStandardPaths>
#include <QTimer>
#include <QVBoxLayout>

#include <memory>

namespace e2c::ui::panels {

namespace {

constexpr int kFeedFrameWidth = 640;
constexpr int kFeedFrameHeight = 360;
constexpr int kFeedFrameBytes = kFeedFrameWidth * kFeedFrameHeight * 3;
constexpr int kTargetPlaybackFps = 24;

QFont makeScaledFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta, bool bold) {
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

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

  const QRegularExpression publishRegex(
      R"(([?&]streamid=)publish:)", QRegularExpression::CaseInsensitiveOption);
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

QFrame* makeFeedCard(const models::AssetLink& asset, QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);
  card->setMinimumHeight(260);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = new QLabel(
      QString("%1 (%2)").arg(asset.callsign, helpers::assetTypeDisplayName(asset.assetTypeId)), card);
  titleLabel->setFont(makeScaledFont(titleLabel->font(), 1.0, 1, true));
  titleLabel->setWordWrap(true);

  auto* statusLabel = new QLabel("CONNECTING", card);
  statusLabel->setFont(makeScaledFont(statusLabel->font(), 0.0, 0, true));
  statusLabel->setAlignment(Qt::AlignTop | Qt::AlignRight);

  headerRow->addWidget(titleLabel, 1);
  headerRow->addWidget(statusLabel, 0, Qt::AlignTop);

  auto* videoContainer = new QFrame(card);
  videoContainer->setFrameShape(QFrame::Box);
  videoContainer->setMinimumHeight(180);

  auto* videoLayout = new QStackedLayout(videoContainer);
  videoLayout->setContentsMargins(0, 0, 0, 0);
  videoLayout->setStackingMode(QStackedLayout::StackAll);

  auto* videoLabel = new QLabel(videoContainer);
  videoLabel->setObjectName(QString("videoFeedWidget_%1").arg(asset.id));
  videoLabel->setAlignment(Qt::AlignCenter);
  videoLabel->setMinimumSize(kFeedFrameWidth, kFeedFrameHeight);
  videoLabel->setPixmap(QPixmap(kFeedFrameWidth, kFeedFrameHeight));

  auto* overlayLabel = new QLabel(videoContainer);
  overlayLabel->setAlignment(Qt::AlignCenter);
  overlayLabel->setWordWrap(true);
  overlayLabel->setMargin(16);
  overlayLabel->setText(QString("Connecting to stream...\n%1").arg(asset.videoStreamUrl));
  overlayLabel->setStyleSheet("background-color: rgba(0, 0, 0, 160); color: white;");
  overlayLabel->setFont(makeScaledFont(overlayLabel->font(), 1.0, 1, true));

  videoLayout->addWidget(videoLabel);
  videoLayout->addWidget(overlayLabel);

  auto* ffmpegProcess = new QProcess(card);
  ffmpegProcess->setProcessChannelMode(QProcess::SeparateChannels);

  auto* detailsBlock = new QWidget(card);
  auto* detailsLayout = new QVBoxLayout(detailsBlock);
  detailsLayout->setContentsMargins(0, 0, 0, 0);
  detailsLayout->setSpacing(2);

  auto* playbackUrlLabel = new QLabel(detailsBlock);
  playbackUrlLabel->setWordWrap(true);
  playbackUrlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  detailsLayout->addWidget(playbackUrlLabel);

  const QStringList lines = {
      QString("Configured URL: %1").arg(asset.videoStreamUrl),
      QString("Mapped Drone: %1").arg(asset.callsign),
      QString("Command Link: %1 %2:%3").arg(asset.linkType, asset.targetIp).arg(asset.port),
  };

  for (const auto& line : lines) {
    auto* lineLabel = new QLabel(line, detailsBlock);
    lineLabel->setWordWrap(true);
    lineLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    detailsLayout->addWidget(lineLabel);
  }

  layout->addLayout(headerRow);
  layout->addWidget(videoContainer, 1);
  layout->addWidget(detailsBlock);

  const auto playbackCandidates =
      std::make_shared<QStringList>(candidatePlaybackUrls(asset.videoStreamUrl));
  const auto playbackIndex = std::make_shared<int>(0);
  const auto frameBuffer = std::make_shared<QByteArray>();
  const auto stderrBuffer = std::make_shared<QString>();
  const auto hasRenderedFrame = std::make_shared<bool>(false);
  const auto currentPlaybackUrl = [playbackCandidates, playbackIndex]() -> QString {
    return playbackCandidates->value(*playbackIndex);
  };
  const auto currentStatus = std::make_shared<QString>("CONNECTING");
  const auto currentOverlay = std::make_shared<QString>(
      QString("Connecting to stream...\n%1").arg(currentPlaybackUrl()));

  const auto refreshPlaybackUi = [statusLabel, overlayLabel, playbackUrlLabel, currentPlaybackUrl,
                                  currentStatus, currentOverlay]() {
    const QString activeUrl = currentPlaybackUrl();
    playbackUrlLabel->setText(QString("Playback URL: %1").arg(activeUrl));
    statusLabel->setText(*currentStatus);
    overlayLabel->setText(*currentOverlay);
    overlayLabel->setVisible(!currentOverlay->isEmpty());
  };

  auto startPlaybackAttempt = std::make_shared<std::function<void()>>();
  auto tryNextPlaybackCandidate = std::make_shared<std::function<bool()>>();

  *startPlaybackAttempt = [ffmpegProcess, playbackCandidates, playbackIndex, frameBuffer,
                           stderrBuffer, hasRenderedFrame, currentStatus, currentOverlay,
                           refreshPlaybackUi, currentPlaybackUrl]() {
    frameBuffer->clear();
    stderrBuffer->clear();
    *hasRenderedFrame = false;

    if (ffmpegProcess->state() != QProcess::NotRunning) {
      ffmpegProcess->kill();
      ffmpegProcess->waitForFinished(1000);
    }

    if (playbackCandidates->isEmpty()) {
      *currentStatus = "ERROR";
      *currentOverlay = "No playback URL configured.";
      refreshPlaybackUi();
      return;
    }

    const QString ffmpegPath = QStandardPaths::findExecutable("ffmpeg");
    if (ffmpegPath.isEmpty()) {
      *currentStatus = "ERROR";
      *currentOverlay = "ffmpeg was not found in PATH.";
      refreshPlaybackUi();
      return;
    }

    *currentStatus = "CONNECTING";
    *currentOverlay = QString("Connecting to stream...\n%1").arg(currentPlaybackUrl());
    refreshPlaybackUi();

    const QString streamUrl = playbackCandidates->at(*playbackIndex);
    const QStringList arguments = {"-hide_banner",    "-loglevel",  "error",
                                   "-fflags",        "nobuffer",    "-flags",
                                   "low_delay",      "-analyzeduration",
                                   "0",              "-probesize",  "32",
                                   "-i",             streamUrl,     "-an",
                                   "-vf",            framePipelineFilter(),
                                   "-f",             "rawvideo",    "-pix_fmt",
                                   "rgb24",          "pipe:1"};

    ffmpegProcess->start(ffmpegPath, arguments);
  };

  *tryNextPlaybackCandidate = [playbackCandidates, playbackIndex, startPlaybackAttempt]() -> bool {
    if (*playbackIndex + 1 >= playbackCandidates->size()) {
      return false;
    }

    ++(*playbackIndex);
    (*startPlaybackAttempt)();
    return true;
  };

  QObject::connect(ffmpegProcess, &QProcess::readyReadStandardOutput, card,
                   [ffmpegProcess, frameBuffer, hasRenderedFrame, currentStatus, currentOverlay,
                    refreshPlaybackUi, videoLabel]() {
                     frameBuffer->append(ffmpegProcess->readAllStandardOutput());
                     const int completeFrameCount = frameBuffer->size() / kFeedFrameBytes;
                     if (completeFrameCount <= 0) {
                       return;
                     }

                     const int newestFrameOffset = (completeFrameCount - 1) * kFeedFrameBytes;
                     const QByteArray frameBytes =
                         frameBuffer->mid(newestFrameOffset, kFeedFrameBytes);
                     const int trailingBytes = frameBuffer->size() % kFeedFrameBytes;
                     if (trailingBytes > 0) {
                       *frameBuffer = frameBuffer->right(trailingBytes);
                     } else {
                       frameBuffer->clear();
                     }

                     QImage frame(reinterpret_cast<const uchar*>(frameBytes.constData()),
                                  kFeedFrameWidth, kFeedFrameHeight, QImage::Format_RGB888);
                     videoLabel->setPixmap(QPixmap::fromImage(frame.copy()));
                     *hasRenderedFrame = true;
                     *currentStatus = "LIVE";
                     currentOverlay->clear();
                     refreshPlaybackUi();
                   });

  QObject::connect(ffmpegProcess, &QProcess::readyReadStandardError, card,
                   [ffmpegProcess, stderrBuffer]() {
                     *stderrBuffer += QString::fromUtf8(ffmpegProcess->readAllStandardError());
                   });

  QObject::connect(ffmpegProcess, &QProcess::errorOccurred, card,
                   [currentStatus, currentOverlay, refreshPlaybackUi, stderrBuffer,
                    tryNextPlaybackCandidate](QProcess::ProcessError) {
                     const QString errorLine = firstMeaningfulErrorLine(*stderrBuffer);
                     if (!errorLine.isEmpty()) {
                       *currentOverlay = errorLine;
                     } else {
                       *currentOverlay = "ffmpeg could not start stream playback.";
                     }

                     *currentStatus = "ERROR";
                     if ((*tryNextPlaybackCandidate)()) {
                       return;
                     }

                     refreshPlaybackUi();
                   });

  QObject::connect(ffmpegProcess,
                   qOverload<int, QProcess::ExitStatus>(&QProcess::finished), card,
                   [hasRenderedFrame, currentStatus, currentOverlay, refreshPlaybackUi, stderrBuffer,
                    tryNextPlaybackCandidate](int, QProcess::ExitStatus) {
                     if (*hasRenderedFrame) {
                       *currentStatus = "ENDED";
                       *currentOverlay = "Stream ended";
                       refreshPlaybackUi();
                       return;
                     }

                     const QString errorLine = firstMeaningfulErrorLine(*stderrBuffer);
                     if (!errorLine.isEmpty()) {
                       *currentOverlay = errorLine;
                     } else {
                       *currentOverlay = "No frames received from stream.";
                     }

                     *currentStatus = "ERROR";
                     if ((*tryNextPlaybackCandidate)()) {
                       return;
                     }

                     refreshPlaybackUi();
                   });

  QObject::connect(card, &QObject::destroyed, ffmpegProcess, [ffmpegProcess]() {
    if (ffmpegProcess->state() == QProcess::NotRunning) {
      return;
    }

    ffmpegProcess->kill();
    ffmpegProcess->waitForFinished(1000);
  });

  (*startPlaybackAttempt)();

  return card;
}

} // namespace

VideoWorkspacePanel::VideoWorkspacePanel(QWidget* parent) : QWidget(parent) {
  setObjectName("videoWorkspacePanel");

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("All-Domain ISR Multi-Stream", this);
  statusLabel_ = new QLabel("No feeds configured", this);
  statusLabel_->setAlignment(Qt::AlignVCenter | Qt::AlignRight);

  headerRow->addWidget(titleLabel);
  headerRow->addStretch();
  headerRow->addWidget(statusLabel_);

  emptyStateLabel_ = new QLabel(
      "No drone feeds configured yet. Select a drone in the roster and use Configure Stream Feed to attach its SRT relay URL.",
      this);
  emptyStateLabel_->setObjectName("videoWorkspaceEmptyStateLabel");
  emptyStateLabel_->setWordWrap(true);

  feedGrid_ = new QGridLayout;
  feedGrid_->setContentsMargins(0, 0, 0, 0);
  feedGrid_->setHorizontalSpacing(theme::kPanelContentSpacing);
  feedGrid_->setVerticalSpacing(theme::kPanelContentSpacing);
  feedGrid_->setColumnStretch(0, 1);
  feedGrid_->setColumnStretch(1, 1);
  feedGrid_->setColumnStretch(2, 1);

  layout->addLayout(headerRow);
  layout->addWidget(emptyStateLabel_);
  layout->addLayout(feedGrid_);
  layout->addStretch();
}

void VideoWorkspacePanel::setAssets(const std::vector<models::AssetLink>& assets) {
  assets_ = assets;
  rebuildFeedGrid();
}

void VideoWorkspacePanel::rebuildFeedGrid() {
  if (feedGrid_ == nullptr) {
    return;
  }

  while (QLayoutItem* item = feedGrid_->takeAt(0)) {
    if (QWidget* widget = item->widget(); widget != nullptr) {
      delete widget;
    }

    delete item;
  }

  int configuredFeedCount = 0;
  int gridIndex = 0;
  for (const auto& asset : assets_) {
    if (asset.videoStreamUrl.trimmed().isEmpty()) {
      continue;
    }

    const int row = gridIndex / 3;
    const int column = gridIndex % 3;
    feedGrid_->addWidget(makeFeedCard(asset, this), row, column);
    ++configuredFeedCount;
    ++gridIndex;
  }

  if (statusLabel_ != nullptr) {
    statusLabel_->setText(configuredFeedCount == 1 ? "1 feed configured"
                                                   : QString("%1 feeds configured")
                                                         .arg(configuredFeedCount));
  }

  if (emptyStateLabel_ != nullptr) {
    emptyStateLabel_->setVisible(configuredFeedCount == 0);
  }
}

} // namespace e2c::ui::panels
