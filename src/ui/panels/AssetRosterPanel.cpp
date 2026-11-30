#include "ui/panels/AssetRosterPanel.h"

#include "domain/assets/AssetTypes.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/models/FleetListModel.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/AssetCardDelegate.h"

#include <QtGlobal>
#include <QEvent>
#include <QItemSelectionModel>
#include <QMouseEvent>
#include <QSignalBlocker>
#include <QString>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListView>
#include <QPushButton>
#include <QTabBar>
#include <QVBoxLayout>

#include <algorithm>

namespace e2c::ui::panels {

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  setMinimumWidth(kMinimumWidth);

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
          [this](int index) { applyFilter(filterTabs_->tabData(index).toString()); });
  rosterLayout->addWidget(filterTabs_);

  assetList_ = new QListView(rosterBox);
  assetList_->setObjectName("assetRosterList");
  assetList_->setSelectionMode(QAbstractItemView::SingleSelection);
  assetList_->setEditTriggers(QAbstractItemView::NoEditTriggers);
  assetList_->setUniformItemSizes(true);
  assetList_->setItemDelegate(new widgets::AssetCardDelegate(assetList_));
  assetList_->viewport()->installEventFilter(this);
  rosterLayout->addWidget(assetList_, 1);

  emptyStateLabel_ = new QLabel("No assets connected yet. Add one to get started.", rosterBox);
  emptyStateLabel_->setObjectName("assetRosterEmptyStateLabel");
  emptyStateLabel_->setWordWrap(true);
  emptyStateLabel_->setAlignment(Qt::AlignCenter);
  // Takes the list's place while there is nothing to list.
  rosterLayout->addWidget(emptyStateLabel_, 1);

  auto* actionLayout = new QVBoxLayout;
  actionLayout->setContentsMargins(0, 0, 0, 0);
  actionLayout->setSpacing(theme::kPanelContentSpacing);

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
  updateEmptyState();
  updateActionButtonState();
}

void AssetRosterPanel::setFleetModel(models::FleetListModel* model,
                                     QItemSelectionModel* selectionModel) {
  if (model_ != nullptr) {
    disconnect(model_, nullptr, this, nullptr);
  }
  if (selectionModel_ != nullptr) {
    disconnect(selectionModel_, nullptr, this, nullptr);
  }

  model_ = model;
  selectionModel_ = selectionModel;
  notifiedAssetId_.clear();
  removedSelectedRow_ = -1;
  pressedRow_ = -1;
  if (assetList_ == nullptr) {
    return;
  }

  assetList_->setModel(model);
  if (model == nullptr || selectionModel == nullptr) {
    updateEmptyState();
    updateActionButtonState();
    return;
  }
  Q_ASSERT(selectionModel->model() == model);
  assetList_->setSelectionModel(selectionModel);

  connect(selectionModel, &QItemSelectionModel::selectionChanged, this,
          &AssetRosterPanel::handleSelectionChanged);
  connect(model, &QAbstractItemModel::rowsInserted, this,
          [this](const QModelIndex&, int first, int) { handleRowsInserted(first); });
  connect(
      model, &QAbstractItemModel::rowsAboutToBeRemoved, this,
      [this](const QModelIndex&, int first, int last) { handleRowsAboutToBeRemoved(first, last); });
  connect(model, &QAbstractItemModel::rowsRemoved, this, &AssetRosterPanel::handleRowsRemoved);
  connect(
      model, &QAbstractItemModel::dataChanged, this,
      [this](const QModelIndex& topLeft, const QModelIndex& bottomRight, const QList<int>& roles) {
        handleDataChanged(topLeft.row(), bottomRight.row(), roles);
      });
  connect(model, &QAbstractItemModel::modelReset, this, [this]() {
    applyFilter(currentFilterAssetTypeId_);
    emit assetCountChanged(model_->rowCount());
    handleSelectionChanged();
  });

  applyFilter(currentFilterAssetTypeId_);
  if (const auto asset = selectedAsset(); asset.has_value()) {
    notifiedAssetId_ = asset->id;
  }
  updateActionButtonState();
}

/**
 * @brief Retrieves the currently selected asset from the shared selection model.
 *
 * @return std::optional<models::AssetLink> The selected asset, or `std::nullopt` when nothing is
 * selected.
 */
std::optional<models::AssetLink> AssetRosterPanel::selectedAsset() const {
  return models::selectedFleetAsset(selectionModel_);
}

bool AssetRosterPanel::eventFilter(QObject* watched, QEvent* event) {
  if (assetList_ != nullptr && watched == assetList_->viewport()) {
    if (event->type() == QEvent::MouseButtonPress) {
      auto* mouseEvent = static_cast<QMouseEvent*>(event);
      if (mouseEvent->button() == Qt::LeftButton) {
        const auto index = assetList_->indexAt(mouseEvent->position().toPoint());
        const int currentSelectedRow = selectedRow();
        pressedRow_ = index.isValid() && index.row() == currentSelectedRow ? index.row() : -1;
      }
    } else if (event->type() == QEvent::MouseButtonRelease) {
      auto* mouseEvent = static_cast<QMouseEvent*>(event);
      if (mouseEvent->button() == Qt::LeftButton) {
        const auto index = assetList_->indexAt(mouseEvent->position().toPoint());
        const int row = index.isValid() ? index.row() : -1;
        const bool shouldToggleOff = row != -1 && row == pressedRow_ && row == selectedRow();
        pressedRow_ = -1;
        if (shouldToggleOff) {
          clearSelection();
          return true;
        }
      }
    }
  }

  return QWidget::eventFilter(watched, event);
}

void AssetRosterPanel::applyFilter(const QString& assetTypeId) {
  currentFilterAssetTypeId_ = assetTypeId;
  if (assetList_ == nullptr || model_ == nullptr) {
    updateEmptyState();
    return;
  }

  for (int row = 0; row < model_->rowCount(); ++row) {
    const auto asset = model_->assetAt(row);
    const bool hidden =
        !assetTypeId.isEmpty() && asset.has_value() && asset->assetTypeId != assetTypeId;
    assetList_->setRowHidden(row, hidden);
  }
  updateEmptyState();

  // Filtering the selected asset out of view clears the selection.
  if (const int row = selectedRow(); row >= 0 && assetList_->isRowHidden(row)) {
    clearSelection();
  }
}

int AssetRosterPanel::selectedRow() const {
  if (selectionModel_ == nullptr) {
    return -1;
  }
  const auto selectedRows = selectionModel_->selectedRows();
  return selectedRows.isEmpty() ? -1 : selectedRows.constFirst().row();
}

void AssetRosterPanel::selectRow(int row) {
  if (selectionModel_ == nullptr || model_ == nullptr) {
    return;
  }
  selectionModel_->setCurrentIndex(model_->index(row), QItemSelectionModel::ClearAndSelect);
}

void AssetRosterPanel::clearSelection() {
  pressedRow_ = -1;
  if (selectionModel_ != nullptr) {
    selectionModel_->clear();
  }
}

void AssetRosterPanel::handleSelectionChanged() {
  // While a row is being removed, QItemSelectionModel drops it from the selection; the roster then
  // picks the neighbour in handleRowsRemoved(), so the transient empty selection is not reported.
  if (applyingSelection_ || (model_ != nullptr && model_->isRemovingRows())) {
    return;
  }

  updateActionButtonState();
  const auto asset = selectedAsset();
  const QString assetId = asset.has_value() ? asset->id : QString();
  if (assetId == notifiedAssetId_) {
    return;
  }
  notifySelectionChanged();
}

void AssetRosterPanel::handleRowsInserted(int first) {
  // A newly added asset is shown under the All filter and becomes the selection.
  if (filterTabs_ != nullptr) {
    const QSignalBlocker blocker(filterTabs_);
    filterTabs_->setCurrentIndex(0);
  }
  applyFilter(QString());

  applyingSelection_ = true;
  selectRow(first);
  applyingSelection_ = false;

  updateActionButtonState();
  emit assetCountChanged(model_ != nullptr ? model_->rowCount() : 0);
  notifySelectionChanged();
}

void AssetRosterPanel::handleRowsAboutToBeRemoved(int first, int last) {
  pressedRow_ = -1;
  const int row = model_ != nullptr ? model_->rowForAssetId(notifiedAssetId_) : -1;
  removedSelectedRow_ = row >= first && row <= last ? first : -1;
}

void AssetRosterPanel::handleRowsRemoved() {
  const int rowCount = model_ != nullptr ? model_->rowCount() : 0;
  const int removedSelectedRow = removedSelectedRow_;
  removedSelectedRow_ = -1;
  updateEmptyState();

  if (removedSelectedRow < 0) {
    updateActionButtonState();
    emit assetCountChanged(rowCount);
    return;
  }

  // The selected asset was removed: select the asset that took its place (or the new last one),
  // unless that asset is filtered out of view.
  const int nextRow = std::min(removedSelectedRow, rowCount - 1);
  applyingSelection_ = true;
  if (nextRow >= 0 && assetList_ != nullptr && !assetList_->isRowHidden(nextRow)) {
    selectRow(nextRow);
  } else {
    clearSelection();
  }
  applyingSelection_ = false;

  updateActionButtonState();
  emit assetCountChanged(rowCount);
  notifySelectionChanged();
}

void AssetRosterPanel::handleDataChanged(int firstRow, int lastRow, const QList<int>& roles) {
  if (!roles.isEmpty() && !roles.contains(models::FleetListModel::AssetLinkRole)) {
    return;
  }

  // Re-announce the selected asset when its link details (for example its video stream) change.
  const int row = selectedRow();
  if (row >= firstRow && row <= lastRow) {
    notifySelectionChanged();
  }
}

void AssetRosterPanel::notifySelectionChanged() {
  if (const auto asset = selectedAsset(); asset.has_value()) {
    notifiedAssetId_ = asset->id;
    emit selectedAssetChanged(*asset);
    return;
  }

  notifiedAssetId_.clear();
  emit selectedAssetCleared();
}

void AssetRosterPanel::updateActionButtonState() {
  if (removeAssetButton_ != nullptr) {
    removeAssetButton_->setEnabled(selectedAsset().has_value());
  }
}

void AssetRosterPanel::updateEmptyState() {
  if (emptyStateLabel_ == nullptr || assetList_ == nullptr) {
    return;
  }

  int visibleRowCount = 0;
  if (model_ != nullptr) {
    for (int row = 0; row < model_->rowCount(); ++row) {
      if (!assetList_->isRowHidden(row)) {
        ++visibleRowCount;
      }
    }
  }
  emptyStateLabel_->setVisible(visibleRowCount == 0);
  assetList_->setVisible(visibleRowCount > 0);
}

} // namespace e2c::ui::panels
