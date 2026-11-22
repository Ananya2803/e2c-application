#pragma once

#include "ui/models/AssetLink.h"

#include <QLabel>
#include <optional>
#include <QObject>
#include <QPointer>
#include <QString>
#include <QWidget>

class QItemSelectionModel;
class QListView;
class QPushButton;
class QTabBar;

namespace e2c::ui::models {
class FleetListModel;
} // namespace e2c::ui::models

namespace e2c::ui::panels {

// Lists the fleet (a FleetListModel) with asset-type filter tabs and Add / Remove actions.
//
// Selection lives in the QItemSelectionModel passed to setFleetModel(), shared with the map and
// sidebars. The roster applies the roster's selection rules to it: a newly added asset is selected
// (and the filter reset to All), removing the selected asset selects its neighbour, clicking the
// selected asset again clears the selection, and filtering out the selected asset clears it.
// selectedAssetChanged / selectedAssetCleared report the outcome.
class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

  // Narrowest width that still fits the action buttons; 300 px is the default width.
  static constexpr int kMinimumWidth = 250;

  // Shows `model` and drives `selectionModel`, which must be a selection model over `model`.
  // Neither is owned; both must outlive the panel or be destroyed with it.
  void setFleetModel(models::FleetListModel* model, QItemSelectionModel* selectionModel);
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
  void applyFilter(const QString& assetTypeId);
  int selectedRow() const;
  void selectRow(int row);
  void clearSelection();
  void handleSelectionChanged();
  void handleRowsInserted(int first);
  void handleRowsAboutToBeRemoved(int first, int last);
  void handleRowsRemoved();
  void handleDataChanged(int firstRow, int lastRow, const QList<int>& roles);
  void notifySelectionChanged();
  void updateActionButtonState();
  void updateEmptyState();

  QListView* assetList_ = nullptr;
  QLabel* emptyStateLabel_ = nullptr;
  QPushButton* removeAssetButton_ = nullptr;
  QTabBar* filterTabs_ = nullptr;
  QPointer<models::FleetListModel> model_;
  QPointer<QItemSelectionModel> selectionModel_;
  QString currentFilterAssetTypeId_;
  // The asset last reported through selectedAssetChanged (empty after selectedAssetCleared).
  QString notifiedAssetId_;
  // Row of the selected asset while it is being removed, so its neighbour can be selected.
  int removedSelectedRow_ = -1;
  int pressedRow_ = -1;
  bool applyingSelection_ = false;
};

} // namespace e2c::ui::panels
