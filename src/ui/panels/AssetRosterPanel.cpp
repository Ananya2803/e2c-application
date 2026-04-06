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

namespace e2c::ui::panels {

namespace {
std::vector<models::AssetLink> seedAssets() {
  return {
      {"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550, "seed-uav-varuna"},
      {"AFIB-01", "usv", 5, "TCP", "192.168.10.50", 5760, "seed-afib-01"},
      {"AUV-BEL-01", "uuv", 6, "Serial", "COM3", 115200, "seed-auv-bel-01"},
  };
}

} // namespace

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  assets_ = seedAssets();
  if (!assets_.empty()) {
    selectedAssetIndex_ = 0;
  }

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

  auto* addAssetButton = new QPushButton("Add New Asset", this);
  addAssetButton->setObjectName("addAssetButton");
  addAssetButton->setAutoDefault(false);
  addAssetButton->setDefault(false);
  addAssetButton->setFixedHeight(theme::kPrimaryButtonHeight);
#ifdef Q_OS_MAC
  addAssetButton->setAttribute(Qt::WA_MacNormalSize, true);
#endif

  connect(addAssetButton, &QPushButton::clicked, this, &AssetRosterPanel::addAssetRequested);

  layout->addWidget(titleLabel);
  layout->addWidget(rosterBox, 1);
  layout->addWidget(addAssetButton);

  filterTabs_->setCurrentIndex(0);
  refreshAssetList();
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
  notifySelectionChanged();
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
    item->setToolTip(QString("%1 | %2 | SysID %3 | %4:%5")
                         .arg(helpers::assetTypeDisplayName(asset.assetTypeId), asset.linkType)
                         .arg(asset.sysId)
                         .arg(asset.targetIp)
                         .arg(asset.port));

    if (index == selectedAssetIndex_) {
      selectedItem = item;
    }
  }

  if (selectedItem == nullptr) {
    const bool hadSelection = selectedAssetIndex_ != -1;
    assetList_->clearSelection();
    assetList_->setCurrentItem(nullptr);
    pressedAssetIndex_ = -1;
    selectedAssetIndex_ = -1;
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
  notifySelectionChanged();
}
} // namespace e2c::ui::panels
