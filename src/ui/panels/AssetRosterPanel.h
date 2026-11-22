#pragma once

#include "ui/models/AssetLink.h"

#include <QLabel>
#include <optional>
#include <QObject>
#include <QString>
#include <QWidget>
#include <vector>

class QListWidget;
class QPushButton;
class QTabBar;

/**
 * Construct an AssetRosterPanel and initialize its UI controls and internal state.
 * @param parent Optional parent widget for ownership and parenting.
 */

/**
 * Add an AssetLink to the panel's internal collection and update the visible list and selection as
 * needed.
 * @param asset AssetLink to add to the roster.
 */

/**
 * Get the currently selected asset.
 * @returns The selected AssetLink if an asset is selected, `std::nullopt` otherwise.
 */

/**
 * Emit the appropriate selection-related signal based on the current selection state.
 */

/**
 * Rebuild or update the displayed list of assets, optionally constrained to a specific asset type.
 * @param assetTypeId If non-empty, only assets matching this type will be shown; if empty, uses the
 * current filter.
 */

/**
 * Set the selected asset index, update the UI selection to match, and notify observers of the
 * change.
 * @param assetIndex Index into the internal asset vector to select, or -1 to clear selection.
 */

/**
 * Emitted when the user requests adding a new asset (for example via the UI).
 */

/**
 * Emitted when the selected asset changes to a valid asset.
 * @param asset The newly selected asset.
 */

/**
 * Emitted when the selection is cleared or becomes invalid.
 */
namespace e2c::ui::panels {

class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

  // Narrowest width that still fits the action buttons; 300 px is the default width.
  static constexpr int kMinimumWidth = 250;

  void setAssets(std::vector<models::AssetLink> assets);
  void addAsset(const models::AssetLink& asset);
  bool removeAsset(const models::AssetLink& asset);
  bool updateAssetVideoStream(const QString& assetId, const QString& videoStreamUrl);
  // The returned reference aliases `assets_` and is only safe to use within the
  // current full-expression. Callers must not retain it across `addAsset()`,
  // which may reallocate the underlying vector.
  const std::vector<models::AssetLink>& assets() const;
  std::optional<models::AssetLink> selectedAsset() const;

protected:
  bool eventFilter(QObject* watched, QEvent* event) override;

signals:
  void addAssetRequested();
  void assetCountChanged(int count);
  void removeAssetRequested(const models::AssetLink& asset);
  void selectedAssetChanged(const models::AssetLink& asset);
  void selectedAssetCleared();

private:
  void clearSelectedAssetIndex();
  void notifySelectionChanged();
  void refreshAssetList(const QString& assetTypeId = QString());
  void setSelectedAssetIndex(int assetIndex);
  void updateActionButtonState();

  QListWidget* assetList_ = nullptr;
  QLabel* emptyStateLabel_ = nullptr;
  QPushButton* removeAssetButton_ = nullptr;
  QTabBar* filterTabs_ = nullptr;
  QString currentFilterAssetTypeId_;
  std::vector<models::AssetLink> assets_;
  int selectedAssetIndex_ = -1;
  int pressedAssetIndex_ = -1;
};

} // namespace e2c::ui::panels
