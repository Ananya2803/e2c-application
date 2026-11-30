#include "ui/panels/SensorWorkspacePanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QElapsedTimer>
#include <QFileInfo>
#include <QFontDatabase>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPainter>
#include <QTimer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoFrame>
#include <QVideoSink>

#include <algorithm>
#include <cmath>
#include <functional>

namespace e2c::ui::panels {

namespace {

constexpr int kOverlayTickMs = 500;
// Converting a frame for painting costs CPU, and a sensor display needs no more than this.
constexpr qint64 kMinFrameIntervalMs = 60;

struct SensorInfo {
  const char* id;
  const char* title;
  const char* role;
  const char* siteCode;
  const char* overlayName;
  double latitude;
  double longitude;
};

// Sites around the default operating area (Delhi).
constexpr SensorInfo kSensors[] = {
    {"acoustic", "Acoustic Array", "Passive acoustic detection and bearing", "GS-01", "ACOUSTIC",
     28.6082, 77.1361},
    {"radar", "Radar - Micro-Doppler", "Rotor micro-Doppler signature", "GS-02", "RADAR", 28.6219,
     77.1527},
    {"rf", "RF Detection", "Control and video link emissions", "GS-03", "RF", 28.6007, 77.1588},
};

QString formatCoordinate(double value, char positive, char negative) {
  return QString("%1°%2").arg(std::abs(value), 0, 'f', 4).arg(value >= 0 ? positive : negative);
}

// A sensor display: the feed drawn to fit, with site, LIVE marker, UTC time and position overlaid
// on the picture the way a fielded sensor console shows them.
class SensorFeedView : public QWidget {
public:
  SensorFeedView(const SensorInfo& sensor, const QString& feedFile,
                 std::function<void(bool)> onSignalChanged, QWidget* parent)
      : QWidget(parent), sensor_(sensor), onSignalChanged_(std::move(onSignalChanged)) {
    setMinimumSize(160, 90);
    setAttribute(Qt::WA_OpaquePaintEvent);

    auto* tick = new QTimer(this);
    tick->setInterval(kOverlayTickMs);
    connect(tick, &QTimer::timeout, this, [this]() {
      blinkOn_ = !blinkOn_;
      update();
    });
    tick->start();

    if (feedFile.isEmpty()) {
      return;
    }
    auto* sink = new QVideoSink(this);
    auto* player = new QMediaPlayer(this);
    // No QAudioOutput is attached, so the feed plays silently.
    player->setVideoSink(sink);
    player->setLoops(QMediaPlayer::Infinite);
    connect(sink, &QVideoSink::videoFrameChanged, this, [this](const QVideoFrame& frame) {
      // Skip conversion while the Sensor View is not on screen.
      if (!isVisible() || (frameClock_.isValid() && frameClock_.elapsed() < kMinFrameIntervalMs)) {
        return;
      }
      frameClock_.start();
      latestFrame_ = frame.toImage();
      setHasSignal(!latestFrame_.isNull());
      update();
    });
    connect(player, &QMediaPlayer::errorOccurred, this, [this]() {
      latestFrame_ = QImage();
      setHasSignal(false);
      update();
    });
    player->setSource(QUrl::fromLocalFile(feedFile));
    player->play();
  }

protected:
  void paintEvent(QPaintEvent*) override {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);
    painter.fillRect(rect(), QColor(6, 9, 14));

    // Site, LIVE, time and position ride in strips above and below the picture, so they never
    // cover the sensor's own display.
    const QRect topStrip(0, 0, width(), kStripHeight);
    const QRect bottomStrip(0, height() - kStripHeight, width(), kStripHeight);
    const QRect picture = rect().adjusted(0, kStripHeight, 0, -kStripHeight);
    if (latestFrame_.isNull()) {
      painter.setPen(QColor(139, 148, 158));
      painter.drawText(picture, Qt::AlignCenter, "Awaiting sensor link");
    } else {
      const QSize fitted = latestFrame_.size().scaled(picture.size(), Qt::KeepAspectRatio);
      painter.drawImage(QRect(QPoint(picture.left() + (picture.width() - fitted.width()) / 2,
                                     picture.top() + (picture.height() - fitted.height()) / 2),
                              fitted),
                        latestFrame_);
    }

    const auto tokens = theme::currentThemeTokens();
    QFont mono = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    mono.setPointSizeF(std::max(8.0, font().pointSizeF() - 0.5));
    mono.setBold(true);
    painter.setFont(mono);

    drawChip(painter, tokens, topStrip, Qt::AlignLeft,
             QString("%1 · %2").arg(sensor_.siteCode, sensor_.overlayName));
    if (hasSignal_) {
      const QRect live = drawChip(painter, tokens, topStrip, Qt::AlignRight, "    LIVE");
      painter.setPen(Qt::NoPen);
      painter.setBrush(blinkOn_ ? tokens.statusCritical : tokens.statusCritical.darker(260));
      painter.drawEllipse(QPointF(live.left() + 12, live.center().y() + 0.5), 4, 4);
      drawChip(painter, tokens, bottomStrip, Qt::AlignLeft,
               QDateTime::currentDateTimeUtc().toString("yyyy-MM-dd HH:mm:ss 'UTC'"));
    }
    drawChip(painter, tokens, bottomStrip, Qt::AlignRight,
             QString("%1  %2").arg(formatCoordinate(sensor_.latitude, 'N', 'S'),
                                   formatCoordinate(sensor_.longitude, 'E', 'W')));
  }

private:
  static constexpr int kStripHeight = 30;

  // A text chip at the left or right end of `strip`, centred vertically in it.
  QRect drawChip(QPainter& painter, const theme::ThemeTokens& tokens, const QRect& strip,
                 Qt::Alignment side, const QString& text) {
    constexpr int sideMargin = 6;
    const QSize chipSize = painter.fontMetrics().size(Qt::TextSingleLine, text) + QSize(14, 8);
    const int x = side.testFlag(Qt::AlignRight) ? strip.right() - sideMargin - chipSize.width()
                                                : strip.left() + sideMargin;
    const QRect chip(QPoint(x, strip.top() + (strip.height() - chipSize.height()) / 2), chipSize);
    painter.setPen(Qt::NoPen);
    painter.setBrush(tokens.overlayScrim);
    painter.drawRoundedRect(chip, 4, 4);
    painter.setPen(tokens.overlayText);
    painter.drawText(chip, Qt::AlignCenter, text);
    return chip;
  }

  void setHasSignal(bool hasSignal) {
    if (hasSignal_ == hasSignal) {
      return;
    }
    hasSignal_ = hasSignal;
    if (onSignalChanged_) {
      onSignalChanged_(hasSignal_);
    }
  }

  SensorInfo sensor_;
  std::function<void(bool)> onSignalChanged_;
  QImage latestFrame_;
  QElapsedTimer frameClock_;
  bool hasSignal_ = false;
  bool blinkOn_ = true;
};

void setSensorStatus(QLabel* label, bool online) {
  label->setText(online ? "ONLINE" : "NO SIGNAL");
  theme::setTone(label, online ? theme::Tone::Nominal : theme::Tone::Offline);
}

} // namespace

SensorWorkspacePanel::SensorWorkspacePanel(QWidget* parent, const QString& feedDirectory)
    : QWidget(parent) {
  setObjectName("sensorWorkspacePanel");
  const QString directory = feedDirectory.isEmpty() ? defaultFeedDirectory() : feedDirectory;

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* headerRow = new QHBoxLayout;
  auto* summary = new QLabel(this);
  summary->setObjectName("sensorNetworkSummary");
  headerRow->addWidget(helpers::makeSectionHeading("Ground Sensor Network", this));
  headerRow->addStretch();
  headerRow->addWidget(summary);
  layout->addLayout(headerRow);

  // Feeds report in after construction, so count the tiles' status labels each time.
  const auto refreshSummary = [this, summary]() {
    const auto labels = findChildren<QLabel*>("sensorStatusLabel");
    const auto online = std::count_if(labels.begin(), labels.end(),
                                      [](QLabel* label) { return label->text() == "ONLINE"; });
    summary->setText(QString("%1 of %2 sensors online").arg(online).arg(labels.size()));
  };

  // The first sensor spans the top row (recordings are wide); the others share the row below.
  auto* grid = new QGridLayout;
  grid->setHorizontalSpacing(theme::kPanelContentSpacing);
  grid->setVerticalSpacing(theme::kPanelContentSpacing);
  grid->setRowStretch(0, 3);
  grid->setRowStretch(1, 2);
  int index = 0;
  for (const auto& sensor : kSensors) {
    auto* tile = new QFrame(this);
    tile->setObjectName(QString("sensorTile_%1").arg(sensor.id));
    tile->setFrameShape(QFrame::StyledPanel);
    tile->setFrameShadow(QFrame::Plain);
    auto* tileLayout = new QVBoxLayout(tile);
    tileLayout->setContentsMargins(14, 12, 14, 14);
    tileLayout->setSpacing(theme::kCompactSpacing);

    auto* titleRow = new QHBoxLayout;
    auto* title = new QLabel(sensor.title, tile);
    title->setFont(helpers::makeScaledBoldFont(title->font(), 1.0, 1));
    auto* status = new QLabel(tile);
    status->setObjectName("sensorStatusLabel");
    setSensorStatus(status, false);
    titleRow->addWidget(title, 1);
    titleRow->addWidget(status);
    tileLayout->addLayout(titleRow);

    auto* role = new QLabel(QString("%1  ·  Site %2").arg(sensor.role, sensor.siteCode), tile);
    role->setObjectName("sensorRoleLabel");
    tileLayout->addWidget(role);

    // The view is a child of the tile, so the status label and panel outlive its callbacks.
    tileLayout->addWidget(new SensorFeedView(
                              sensor, findFeedFile(directory, sensor.id),
                              [status, refreshSummary](bool online) {
                                setSensorStatus(status, online);
                                refreshSummary();
                              },
                              tile),
                          1);

    if (index == 0) {
      grid->addWidget(tile, 0, 0, 1, static_cast<int>(std::size(kSensors)) - 1);
    } else {
      grid->addWidget(tile, 1, index - 1);
    }
    ++index;
  }
  layout->addLayout(grid, 1);
  refreshSummary();
}

QString SensorWorkspacePanel::defaultFeedDirectory() {
  const QString besideApp = QCoreApplication::applicationDirPath() + "/sensor-feeds";
  if (QFileInfo(besideApp).isDir()) {
    return besideApp;
  }
  return QStringLiteral(E2C_SENSOR_FEED_SOURCE_DIR);
}

QString SensorWorkspacePanel::findFeedFile(const QString& directory, const QString& sensorId) {
  const QFileInfoList matches =
      QDir(directory).entryInfoList({sensorId + ".*"}, QDir::Files, QDir::Name);
  return matches.isEmpty() ? QString() : matches.first().absoluteFilePath();
}

} // namespace e2c::ui::panels
