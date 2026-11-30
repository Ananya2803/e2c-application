#include "ui/panels/VideoWorkspacePanel.h"

#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/models/FleetListModel.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/VideoFeedSurface.h"

#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLayoutItem>
#include <QList>
#include <QPointer>
#include <QPushButton>
#include <QResizeEvent>
#include <QScrollArea>
#include <QStringList>
#include <QUuid>
#include <QVBoxLayout>

#include <algorithm>

namespace e2c::ui::panels {

namespace {

constexpr int kMinimumFeedCardWidth = 420;

struct FeedCardData {
  QString id;
  QString title;
  QString configuredUrl;
  QStringList details;
};

QFrame* makeFeedCard(const FeedCardData& feed, QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);
  card->setMinimumHeight(320);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(16, 14, 16, 14);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = new QLabel(feed.title, card);
  titleLabel->setFont(helpers::makeScaledBoldFont(titleLabel->font(), 1.0, 1));
  titleLabel->setWordWrap(true);

  auto* statusLabel = new QLabel("OFFLINE", card);
  statusLabel->setFont(helpers::makeScaledBoldFont(statusLabel->font(), 0.0, 0));
  statusLabel->setAlignment(Qt::AlignTop | Qt::AlignRight);

  headerRow->addWidget(titleLabel, 1);
  headerRow->addWidget(statusLabel, 0, Qt::AlignTop);

  auto* surface = new widgets::VideoFeedSurface(card);
  surface->setObjectName(QString("videoFeedWidget_%1").arg(feed.id));

  auto* detailsBlock = new QWidget(card);
  auto* detailsLayout = new QVBoxLayout(detailsBlock);
  detailsLayout->setContentsMargins(0, 0, 0, 0);
  detailsLayout->setSpacing(2);

  auto* playbackUrlLabel = new QLabel("Playback URL: pending", detailsBlock);
  playbackUrlLabel->setWordWrap(true);
  playbackUrlLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  detailsLayout->addWidget(playbackUrlLabel);

  for (const auto& line : feed.details) {
    auto* lineLabel = new QLabel(line, detailsBlock);
    lineLabel->setWordWrap(true);
    lineLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    detailsLayout->addWidget(lineLabel);
  }

  // The labels are children of the card and may be destroyed before the surface while the card
  // is torn down, so the slot only touches them through guarded pointers.
  QObject::connect(surface, &widgets::VideoFeedSurface::playbackStateChanged, card,
                   [statusLabel = QPointer<QLabel>(statusLabel),
                    playbackUrlLabel = QPointer<QLabel>(playbackUrlLabel)](
                       const QString& statusText, const QString&, const QString& playbackUrl) {
                     if (statusLabel != nullptr) {
                       statusLabel->setText(statusText);
                     }
                     if (playbackUrlLabel != nullptr) {
                       playbackUrlLabel->setText(
                           playbackUrl.isEmpty() ? QString("Playback URL: pending")
                                                 : QString("Playback URL: %1").arg(playbackUrl));
                     }
                   });
  surface->setStreamUrl(feed.configuredUrl);

  layout->addLayout(headerRow);
  layout->addWidget(surface, 1);
  layout->addWidget(detailsBlock);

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
  addExternalCameraButton_ = new QPushButton("Add External Camera", this);
  addExternalCameraButton_->setObjectName("addExternalCameraButton");
  addExternalCameraButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  helpers::applyNativeButtonSizing(addExternalCameraButton_);
  connect(addExternalCameraButton_, &QPushButton::clicked, this,
          &VideoWorkspacePanel::addExternalCameraRequested);

  statusLabel_ = new QLabel("No feeds configured", this);
  statusLabel_->setAlignment(Qt::AlignVCenter | Qt::AlignRight);

  headerRow->addWidget(titleLabel);
  headerRow->addStretch();
  headerRow->addWidget(addExternalCameraButton_);
  headerRow->addWidget(statusLabel_);

  emptyStateLabel_ = new QLabel("<b>No video feeds yet</b><br>Use <b>Add External Camera</b>, or "
                                "give an asset a video stream when you add it or from its "
                                "Telemetry tab.",
                                this);
  emptyStateLabel_->setObjectName("videoWorkspaceEmptyStateLabel");
  emptyStateLabel_->setWordWrap(true);
  emptyStateLabel_->setAlignment(Qt::AlignCenter);

  feedScrollArea_ = new QScrollArea(this);
  feedScrollArea_->setWidgetResizable(true);
  feedScrollArea_->setFrameShape(QFrame::NoFrame);

  auto* feedContent = new QWidget(feedScrollArea_);
  auto* feedContentLayout = new QVBoxLayout(feedContent);
  feedContentLayout->setContentsMargins(0, 0, 0, 0);
  feedContentLayout->setSpacing(0);

  feedGrid_ = new QGridLayout;
  feedGrid_->setContentsMargins(0, 0, 0, 0);
  feedGrid_->setHorizontalSpacing(theme::kPanelContentSpacing);
  feedGrid_->setVerticalSpacing(theme::kPanelContentSpacing);

  feedContentLayout->addLayout(feedGrid_);
  feedContentLayout->addStretch();
  feedScrollArea_->setWidget(feedContent);

  layout->addLayout(headerRow);
  layout->addWidget(emptyStateLabel_, 1);
  layout->addWidget(feedScrollArea_, 1);
}

void VideoWorkspacePanel::addExternalCameraFeed(const QString& displayName,
                                                const QString& streamUrl) {
  const QString trimmedStreamUrl = streamUrl.trimmed();
  if (trimmedStreamUrl.isEmpty()) {
    return;
  }

  const QString trimmedDisplayName = displayName.trimmed();
  externalCameraFeeds_.push_back(
      {QUuid::createUuid().toString(QUuid::WithoutBraces),
       trimmedDisplayName.isEmpty()
           ? QString("External Camera %1").arg(externalCameraFeeds_.size() + 1)
           : trimmedDisplayName,
       trimmedStreamUrl});
  rebuildFeedGrid();
}

void VideoWorkspacePanel::setFleetModel(const models::FleetListModel* model) {
  if (model == nullptr) {
    setAssets({});
    return;
  }
  const auto refreshAssets = [this, model]() { setAssets(model->assets()); };
  connect(model, &QAbstractItemModel::rowsInserted, this, refreshAssets);
  connect(model, &QAbstractItemModel::rowsRemoved, this, refreshAssets);
  connect(model, &QAbstractItemModel::modelReset, this, refreshAssets);
  connect(model, &QAbstractItemModel::dataChanged, this,
          [refreshAssets](const QModelIndex&, const QModelIndex&, const QList<int>& roles) {
            if (roles.isEmpty() || roles.contains(models::FleetListModel::AssetLinkRole)) {
              refreshAssets();
            }
          });
  refreshAssets();
}

void VideoWorkspacePanel::setAssets(const std::vector<models::AssetLink>& assets) {
  assets_ = assets;
  rebuildFeedGrid();
}

void VideoWorkspacePanel::resizeEvent(QResizeEvent* event) {
  QWidget::resizeEvent(event);

  // A resize only moves the existing cards; rebuilding would destroy every VideoFeedSurface and
  // restart its ffmpeg stream.
  const int currentColumnCount = feedColumnCount();
  if (currentColumnCount != lastFeedColumnCount_) {
    reflowFeedGrid();
  }
}

int VideoWorkspacePanel::feedColumnCount() const {
  if (feedScrollArea_ == nullptr || feedScrollArea_->viewport() == nullptr) {
    return 1;
  }

  return std::max(1, feedScrollArea_->viewport()->width() / kMinimumFeedCardWidth);
}

void VideoWorkspacePanel::rebuildFeedGrid() {
  if (feedGrid_ == nullptr) {
    return;
  }

  // Only a change to the feed list tears the cards (and their ffmpeg streams) down.
  for (QFrame* card : feedCards_) {
    delete card;
  }
  feedCards_.clear();

  QList<FeedCardData> feeds;
  feeds.reserve(static_cast<qsizetype>(assets_.size() + externalCameraFeeds_.size()));

  for (const auto& asset : assets_) {
    if (asset.videoStreamUrl.trimmed().isEmpty()) {
      continue;
    }

    feeds.append(
        {asset.id,
         QString("%1 (%2)").arg(asset.callsign, helpers::assetTypeDisplayName(asset.assetTypeId)),
         asset.videoStreamUrl,
         {QString("Configured URL: %1").arg(asset.videoStreamUrl),
          QString("Mapped Asset: %1").arg(asset.callsign),
          QString("Command Link: %1 %2:%3").arg(asset.linkType, asset.targetIp).arg(asset.port)}});
  }

  for (const auto& externalFeed : externalCameraFeeds_) {
    feeds.append({externalFeed.id,
                  QString("%1 (External)").arg(externalFeed.displayName),
                  externalFeed.streamUrl,
                  {QString("Configured URL: %1").arg(externalFeed.streamUrl),
                   QString("Mapped Asset: External Camera"),
                   QString("Source: %1").arg(externalFeed.displayName)}});
  }

  feedCards_.reserve(static_cast<std::size_t>(feeds.size()));
  for (const auto& feed : feeds) {
    feedCards_.push_back(makeFeedCard(feed, this));
  }

  reflowFeedGrid();

  if (statusLabel_ != nullptr) {
    statusLabel_->setText(feeds.size() == 1 ? "1 feed configured"
                                            : QString("%1 feeds configured").arg(feeds.size()));
  }

  if (emptyStateLabel_ != nullptr) {
    emptyStateLabel_->setVisible(feeds.isEmpty());
    // The message takes the empty grid's place, centred, instead of sitting above blank space.
    feedScrollArea_->setVisible(!feeds.isEmpty());
  }
}

void VideoWorkspacePanel::reflowFeedGrid() {
  if (feedGrid_ == nullptr) {
    return;
  }

  // Detach the layout items only; the cards themselves stay alive and are re-added below.
  while (QLayoutItem* item = feedGrid_->takeAt(0)) {
    delete item;
  }

  const int columnCount = feedColumnCount();
  lastFeedColumnCount_ = columnCount;
  for (int column = 0; column < std::max(4, columnCount + 1); ++column) {
    feedGrid_->setColumnStretch(column, column < columnCount ? 1 : 0);
  }

  int gridIndex = 0;
  for (QFrame* card : feedCards_) {
    const int row = gridIndex / columnCount;
    const int column = gridIndex % columnCount;
    feedGrid_->addWidget(card, row, column);
    ++gridIndex;
  }
}

} // namespace e2c::ui::panels
