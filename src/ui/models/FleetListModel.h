#pragma once

#include "application/fleet/FleetService.h"
#include "ui/models/AssetLink.h"

#include <QAbstractListModel>
#include <QPointer>

#include <optional>
#include <vector>

class QItemSelectionModel;

namespace e2c::ui::models {

// Presents FleetService's assets as a list, newest first (the order the roster shows). Views
// share one QItemSelectionModel over this model so the roster, map and sidebars agree on the
// selected asset.
//
// The model keeps a copy of each row's AssetLink, so a row still answers AssetLinkRole while
// rowsAboutToBeRemoved is being delivered (FleetService has already dropped the asset by then).
class FleetListModel : public QAbstractListModel {
  Q_OBJECT

public:
  enum Role {
    AssetIdRole = Qt::UserRole + 1,
    AssetLinkRole,
    CallsignRole,
    AssetTypeRole,
    LinkStateRole,
    ArmedRole,
    FlightModeRole,
    BatteryPercentRole,
    SatellitesRole,
    RelativeAltitudeRole,
    LastUpdateAgeRole,
  };

  // Roles whose value comes from the AssetLink; dataChanged carries these when an asset is edited.
  static QList<int> assetLinkRoles();
  // Roles whose value comes from the link state or live telemetry; dataChanged carries these on
  // every FleetService::refreshed().
  static QList<int> telemetryRoles();

  explicit FleetListModel(application::fleet::FleetService* service, QObject* parent = nullptr);

  int rowCount(const QModelIndex& parent = QModelIndex()) const override;
  QVariant data(const QModelIndex& index, int role = Qt::DisplayRole) const override;
  QHash<int, QByteArray> roleNames() const override;

  std::optional<AssetLink> assetAt(int row) const;
  int rowForAssetId(const QString& assetId) const;
  QModelIndex indexForAssetId(const QString& assetId) const;
  const std::vector<AssetLink>& assets() const;

  // True between beginRemoveRows() and endRemoveRows(). QItemSelectionModel announces the removed
  // row's deselection in that window; views use this to tell it apart from an operator deselect.
  bool isRemovingRows() const;

private:
  void handleAssetAdded(const QString& assetId);
  void handleAssetRemoved(const QString& assetId);
  void handleAssetChanged(const QString& assetId);
  void handleRefreshed();

  QPointer<application::fleet::FleetService> service_;
  std::vector<AssetLink> rows_;
  bool removingRows_ = false;
};

// The single asset selected in `selectionModel`, or nullopt when nothing is selected.
std::optional<AssetLink> selectedFleetAsset(const QItemSelectionModel* selectionModel);

} // namespace e2c::ui::models
