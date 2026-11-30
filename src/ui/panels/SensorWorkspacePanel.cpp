#include "ui/panels/SensorWorkspacePanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QMediaPlayer>
#include <QPointer>
#include <QUrl>
#include <QVBoxLayout>
#include <QVideoWidget>

namespace e2c::ui::panels {

namespace {

constexpr int kSensorColumns = 2;

struct SensorInfo {
  const char* id;
  const char* title;
  const char* role;
};

constexpr SensorInfo kSensors[] = {
    {"acoustic", "Acoustic Array", "Passive acoustic detection and bearing"},
    {"radar", "Radar - Micro-Doppler", "Rotor micro-Doppler signature"},
    {"rf", "RF Detection", "Control and video link emissions"},
};

QFrame* makeSensorTile(const SensorInfo& sensor, const QString& feedFile, QWidget* parent) {
  auto* tile = new QFrame(parent);
  tile->setObjectName(QString("sensorTile_%1").arg(sensor.id));
  tile->setFrameShape(QFrame::StyledPanel);
  tile->setFrameShadow(QFrame::Plain);

  auto* layout = new QVBoxLayout(tile);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* headerRow = new QHBoxLayout;
  auto* titleLabel = new QLabel(sensor.title, tile);
  titleLabel->setFont(helpers::makeScaledBoldFont(titleLabel->font(), 1.0, 1));
  auto* statusLabel = new QLabel(feedFile.isEmpty() ? "NO SIGNAL" : "ACTIVE", tile);
  statusLabel->setObjectName("sensorStatusLabel");
  statusLabel->setFont(helpers::makeScaledBoldFont(statusLabel->font(), 0.0, 0));
  headerRow->addWidget(titleLabel, 1);
  headerRow->addWidget(statusLabel, 0, Qt::AlignTop);

  layout->addLayout(headerRow);
  layout->addWidget(new QLabel(sensor.role, tile));

  if (feedFile.isEmpty()) {
    auto* placeholder = new QLabel("Awaiting sensor link", tile);
    placeholder->setAlignment(Qt::AlignCenter);
    layout->addWidget(placeholder, 1);
    return tile;
  }

  auto* video = new QVideoWidget(tile);
  auto* player = new QMediaPlayer(tile);
  // No QAudioOutput is attached, so the feed plays silently.
  player->setVideoOutput(video);
  player->setLoops(QMediaPlayer::Infinite);
  QObject::connect(player, &QMediaPlayer::errorOccurred, tile,
                   [statusLabel = QPointer<QLabel>(statusLabel)]() {
                     if (statusLabel != nullptr) {
                       statusLabel->setText("NO SIGNAL");
                     }
                   });
  player->setSource(QUrl::fromLocalFile(feedFile));
  player->play();
  layout->addWidget(video, 1);
  return tile;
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
  layout->addWidget(helpers::makeSectionHeading("Ground Sensor Network", this));

  auto* grid = new QGridLayout;
  grid->setHorizontalSpacing(theme::kPanelContentSpacing);
  grid->setVerticalSpacing(theme::kPanelContentSpacing);
  int index = 0;
  for (const auto& sensor : kSensors) {
    grid->addWidget(makeSensorTile(sensor, findFeedFile(directory, sensor.id), this),
                    index / kSensorColumns, index % kSensorColumns);
    ++index;
  }
  layout->addLayout(grid, 1);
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
