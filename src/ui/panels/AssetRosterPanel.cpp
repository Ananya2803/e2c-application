#include "ui/panels/AssetRosterPanel.h"

#include "ui/helpers/AssetDisplay.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QtGlobal>
#include <QEvent>
#include <QListWidgetItem>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QString>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTabBar>
#include <QVBoxLayout>
#include <QUuid>

#include <algorithm>
#include <utility>

namespace e2c::ui::panels {

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  setFixedWidth(300);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("Asset Roster", this);
  auto* rosterBox = new QGroupBox(this);
  rosterBox->setAccessibleName("Asset Roster");
  auto* rosterLayout = new QVBoxLayout(rosterBox);
  rosterLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                   theme::kPanelContentPadding, theme::kPanelContentPadding);
  rosterLayout->setSpacing(theme::kPanelContentSpacing);

  filterTabs_ = new QTabBar(rosterBox);
  filterTabs_->setObjectName("assetFilterTabs");
  filterTabs_->setDrawBase(false);
  filterTabs_->setExpanding(false);
  filterTabs_->setUsesScrollButtons(true);
  filterTabs_->setElideMode(Qt::ElideRight);
  filterTabs_->addTab("All");
  filterTabs_->setTabData(0, QString());

  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    const int tabIndex = filterTabs_->addTab(QString::fromStdString(assetType.displayName));
    filterTabs_->setTabData(tabIndex, QString::fromStdString(assetType.id));
  }

  connect(filterTabs_, &QTabBar::currentChanged, this,
          [this](int index) { refreshAssetList(filterTabs_->tabData(index).toString()); });
  rosterLayout->addWidget(filterTabs_);

  assetList_ = new QListWidget(rosterBox);
  assetList_->setObjectName("assetRosterList");
  assetList_->viewport()->installEventFilter(this);
  connect(assetList_, &QListWidget::itemSelectionChanged, this, [this]() {
    if (assetList_ == nullptr) {
      return;
    }

    const auto selectedItems = assetList_->selectedItems();
    if (selectedItems.isEmpty()) {
      clearSelectedAssetIndex();
      return;
    }

    setSelectedAssetIndex(selectedItems.constFirst()->data(Qt::UserRole).toInt());
  });
  rosterLayout->addWidget(assetList_, 1);

  emptyStateLabel_ = new QLabel("No assets connected yet. Add one to get started.", rosterBox);
  emptyStateLabel_->setObjectName("assetRosterEmptyStateLabel");
  emptyStateLabel_->setWordWrap(true);
  rosterLayout->addWidget(emptyStateLabel_);

  auto* actionLayout = new QVBoxLayout;
  actionLayout->setContentsMargins(0, 0, 0, 0);
  actionLayout->setSpacing(theme::kPanelContentSpacing);

  configureVideoStreamButton_ = new QPushButton("Configure Stream Feed", this);
  configureVideoStreamButton_->setObjectName("configureVideoStreamButton");
  configureVideoStreamButton_->setAutoDefault(false);
  configureVideoStreamButton_->setDefault(false);
  configureVideoStreamButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  configureVideoStreamButton_->setEnabled(false);
#ifdef Q_OS_MAC
  configureVideoStreamButton_->setAttribute(Qt::WA_MacNormalSize, true);
#endif
  connect(configureVideoStreamButton_, &QPushButton::clicked, this, [this]() {
    const auto asset = selectedAsset();
    if (!asset.has_value()) {
      return;
    }

    emit configureVideoStreamRequested(*asset);
  });
  actionLayout->addWidget(configureVideoStreamButton_);

  auto* actionRow = new QHBoxLayout;
  actionRow->setContentsMargins(0, 0, 0, 0);
  actionRow->setSpacing(theme::kPanelContentSpacing);

  removeAssetButton_ = new QPushButton("Disconnect / Remove", this);
  removeAssetButton_->setObjectName("removeAssetButton");
  removeAssetButton_->setAutoDefault(false);
  removeAssetButton_->setDefault(false);
  removeAssetButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  removeAssetButton_->setEnabled(false);
#ifdef Q_OS_MAC
  removeAssetButton_->setAttribute(Qt::WA_MacNormalSize, true);
#endif
  connect(removeAssetButton_, &QPushButton::clicked, this, [this]() {
    const auto asset = selectedAsset();
    if (!asset.has_value()) {
      return;
    }

    emit removeAssetRequested(*asset);
  });
  actionRow->addWidget(removeAssetButton_);

  auto* addAssetButton = new QPushButton("Add New Asset", this);
  addAssetButton->setObjectName("addAssetButton");
  addAssetButton->setAutoDefault(false);
  addAssetButton->setDefault(false);
  addAssetButton->setFixedHeight(theme::kPrimaryButtonHeight);
#ifdef Q_OS_MAC
  addAssetButton->setAttribute(Qt::WA_MacNormalSize, true);
#endif

  connect(addAssetButton, &QPushButton::clicked, this, &AssetRosterPanel::addAssetRequested);
  actionRow->addWidget(addAssetButton);

  layout->addWidget(titleLabel);
  layout->addWidget(rosterBox, 1);
  actionLayout->addLayout(actionRow);
  layout->addLayout(actionLayout);

  filterTabs_->setCurrentIndex(0);
  refreshAssetList();
  updateActionButtonState();
}

void AssetRosterPanel::setAssets(std::vector<models::AssetLink> assets) {
  assets_ = std::move(assets);
  selectedAssetIndex_ = assets_.empty() ? -1 : 0;
  refreshAssetList(currentFilterAssetTypeId_);
  updateActionButtonState();
  emit assetCountChanged(static_cast<int>(assets_.size()));
  notifySelectionChanged();
}

/**
 * @brief Adds an asset to the roster and refreshes the visible asset list.
 *
 * If the provided asset has an empty `id`, a new UUID (without braces) is assigned.
 * The asset is inserted at the front of the internal list, the filter tab is reset
 * to "All" (tab index 0) while tab signals are blocked, the current selection is cleared,
 * and the displayed list is refreshed without an asset-type filter.
 *
 * @param asset AssetLink to add; a new UUID will be generated if `asset.id` is empty.
 */
void AssetRosterPanel::addAsset(const models::AssetLink& asset) {
  auto assetToAdd = asset;
  if (assetToAdd.id.isEmpty()) {
    assetToAdd.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  }

  assets_.insert(assets_.begin(), assetToAdd);

  if (filterTabs_ != nullptr) {
    const QSignalBlocker blocker(filterTabs_);
    filterTabs_->setCurrentIndex(0);
  }

  selectedAssetIndex_ = 0;
  refreshAssetList(QString());
  updateActionButtonState();
  emit assetCountChanged(static_cast<int>(assets_.size()));
  notifySelectionChanged();
}

bool AssetRosterPanel::removeAsset(const models::AssetLink& asset) {
  const auto assetIt = std::find_if(assets_.cbegin(), assets_.cend(),
                                    [&asset](const models::AssetLink& existingAsset) {
                                      return assetLinksMatch(existingAsset, asset);
                                    });
  if (assetIt == assets_.cend()) {
    return false;
  }

  const int removedIndex = static_cast<int>(std::distance(assets_.cbegin(), assetIt));
  assets_.erase(assets_.begin() + removedIndex);
  pressedAssetIndex_ = -1;

  bool shouldNotifySelection = false;
  if (selectedAssetIndex_ == removedIndex) {
    shouldNotifySelection = true;
    if (assets_.empty()) {
      selectedAssetIndex_ = -1;
    } else if (removedIndex >= static_cast<int>(assets_.size())) {
      selectedAssetIndex_ = static_cast<int>(assets_.size()) - 1;
    }
  } else if (selectedAssetIndex_ > removedIndex) {
    --selectedAssetIndex_;
  }

  refreshAssetList(currentFilterAssetTypeId_);
  updateActionButtonState();
  emit assetCountChanged(static_cast<int>(assets_.size()));
  if (shouldNotifySelection && (selectedAssetIndex_ != -1 || assets_.empty())) {
    notifySelectionChanged();
  }

  return true;
}

bool AssetRosterPanel::updateAssetVideoStream(const QString& assetId, const QString& videoStreamUrl) {
  const auto assetIt =
      std::find_if(assets_.begin(), assets_.end(),
                   [&assetId](const models::AssetLink& asset) { return asset.id == assetId; });
  if (assetIt == assets_.end()) {
    return false;
  }

  const QString trimmedVideoStreamUrl = videoStreamUrl.trimmed();
  if (assetIt->videoStreamUrl == trimmedVideoStreamUrl) {
    return true;
  }

  assetIt->videoStreamUrl = trimmedVideoStreamUrl;
  refreshAssetList(currentFilterAssetTypeId_);
  updateActionButtonState();

  if (selectedAssetIndex_ >= 0 && selectedAssetIndex_ < static_cast<int>(assets_.size()) &&
      assets_[selectedAssetIndex_].id == assetId) {
    notifySelectionChanged();
  }

  return true;
}

const std::vector<models::AssetLink>& AssetRosterPanel::assets() const {
  return assets_;
}

/**
 * @brief Retrieves the currently selected asset from the roster.
 *
 * @return std::optional<models::AssetLink> The selected asset when the internal selection index is
 * within range, `std::nullopt` when no asset is selected or the index is out of range.
 */
std::optional<models::AssetLink> AssetRosterPanel::selectedAsset() const {
  if (selectedAssetIndex_ < 0 || selectedAssetIndex_ >= static_cast<int>(assets_.size())) {
    return std::nullopt;
  }

  return assets_[selectedAssetIndex_];
}

bool AssetRosterPanel::eventFilter(QObject* watched, QEvent* event) {
  if (assetList_ != nullptr && watched == assetList_->viewport()) {
    if (event->type() == QEvent::MouseButtonPress) {
      auto* mouseEvent = static_cast<QMouseEvent*>(event);
      if (mouseEvent->button() == Qt::LeftButton) {
        const auto* item = assetList_->itemAt(mouseEvent->position().toPoint());
        pressedAssetIndex_ =
            item != nullptr && item->data(Qt::UserRole).toInt() == selectedAssetIndex_
                ? item->data(Qt::UserRole).toInt()
                : -1;
      }
    } else if (event->type() == QEvent::MouseButtonRelease) {
      auto* mouseEvent = static_cast<QMouseEvent*>(event);
      if (mouseEvent->button() == Qt::LeftButton) {
        const auto* item = assetList_->itemAt(mouseEvent->position().toPoint());
        const int assetIndex = item != nullptr ? item->data(Qt::UserRole).toInt() : -1;
        const bool shouldToggleOff = assetIndex != -1 && assetIndex == pressedAssetIndex_ &&
                                     assetIndex == selectedAssetIndex_;
        pressedAssetIndex_ = -1;
        if (shouldToggleOff) {
          clearSelectedAssetIndex();
          return true;
        }
      }
    }
  }

  return QWidget::eventFilter(watched, event);
}

void AssetRosterPanel::clearSelectedAssetIndex() {
  pressedAssetIndex_ = -1;

  if (assetList_ != nullptr) {
    const QSignalBlocker blocker(assetList_);
    assetList_->clearSelection();
    assetList_->setCurrentItem(nullptr);
  }

  if (selectedAssetIndex_ == -1) {
    return;
  }

  selectedAssetIndex_ = -1;
  updateActionButtonState();
  notifySelectionChanged();
}

void AssetRosterPanel::notifySelectionChanged() {
  if (const auto asset = selectedAsset(); asset.has_value()) {
    emit selectedAssetChanged(*asset);
    return;
  }

  emit selectedAssetCleared();
}

void AssetRosterPanel::refreshAssetList(const QString& assetTypeId) {
  if (assetList_ == nullptr) {
    return;
  }

  currentFilterAssetTypeId_ = assetTypeId;
  const QSignalBlocker blocker(assetList_);
  assetList_->clear();
  QListWidgetItem* selectedItem = nullptr;

  for (int index = 0; index < static_cast<int>(assets_.size()); ++index) {
    const auto& asset = assets_[index];
    if (!assetTypeId.isEmpty() && asset.assetTypeId != assetTypeId) {
      continue;
    }

    auto* item = new QListWidgetItem(asset.callsign, assetList_);
    item->setData(Qt::UserRole, index);
    item->setToolTip(QString("%1 | %2 | SysID %3 | %4:%5 | Stream %6")
                         .arg(helpers::assetTypeDisplayName(asset.assetTypeId), asset.linkType)
                         .arg(asset.sysId)
                         .arg(asset.targetIp)
                         .arg(asset.port)
                         .arg(asset.videoStreamUrl.isEmpty() ? "not configured"
                                                             : asset.videoStreamUrl));

    if (index == selectedAssetIndex_) {
      selectedItem = item;
    }
  }

  if (emptyStateLabel_ != nullptr) {
    emptyStateLabel_->setVisible(assetList_->count() == 0);
  }

  if (selectedItem == nullptr) {
    const bool hadSelection = selectedAssetIndex_ != -1;
    assetList_->clearSelection();
    assetList_->setCurrentItem(nullptr);
    pressedAssetIndex_ = -1;
    selectedAssetIndex_ = -1;
    updateActionButtonState();
    if (hadSelection) {
      notifySelectionChanged();
    }
    return;
  }

  const int targetAssetIndex = selectedItem->data(Qt::UserRole).toInt();
  const bool selectionChanged = targetAssetIndex != selectedAssetIndex_;

  assetList_->setCurrentItem(selectedItem);
  selectedItem->setSelected(true);

  if (selectionChanged || selectedAssetIndex_ == -1) {
    setSelectedAssetIndex(targetAssetIndex);
  }
}

void AssetRosterPanel::setSelectedAssetIndex(int assetIndex) {
  if (assetIndex == -1) {
    clearSelectedAssetIndex();
    return;
  }

  if (assetIndex < 0 || assetIndex >= static_cast<int>(assets_.size())) {
    return;
  }

  if (assetIndex == selectedAssetIndex_) {
    return;
  }

  selectedAssetIndex_ = assetIndex;
  updateActionButtonState();
  notifySelectionChanged();
}

void AssetRosterPanel::updateActionButtonState() {
  const auto asset = selectedAsset();

  if (removeAssetButton_ != nullptr) {
    removeAssetButton_->setEnabled(asset.has_value());
  }

  if (configureVideoStreamButton_ == nullptr) {
    return;
  }

  configureVideoStreamButton_->setEnabled(asset.has_value());
  configureVideoStreamButton_->setText(asset.has_value() && !asset->videoStreamUrl.isEmpty()
                                           ? "Update Stream Feed"
                                           : "Configure Stream Feed");
}
} // namespace e2c::ui::panels
