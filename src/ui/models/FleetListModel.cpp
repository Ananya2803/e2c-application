#include "ui/models/FleetListModel.h"

#include "ui/helpers/AssetDisplay.h"

#include <QItemSelectionModel>

#include <algorithm>

namespace e2c::ui::models {

namespace {

template <typename T> QVariant optionalVariant(const std::optional<T>& value) {
  return value.has_value() ? QVariant::fromValue(*value) : QVariant();
}

QString rosterLabel(const AssetLink& asset) {
  return asset.managedPlatform ? QString("%1  [Managed]").arg(asset.callsign) : asset.callsign;
}

QString rosterToolTip(const AssetLink& asset) {
  return QString("%1 | %2 | SysID %3 | %4:%5 | Stream %6%7")
      .arg(helpers::assetTypeDisplayName(asset.assetTypeId), asset.linkType)
      .arg(asset.sysId)
      .arg(asset.targetIp)
      .arg(asset.port)
      .arg(asset.videoStreamUrl.isEmpty() ? "not configured" : asset.videoStreamUrl)
      .arg(asset.managedPlatform ? QString(" | Managed platform %1").arg(asset.platformId)
                                 : QString());
}

} // namespace

QList<int> FleetListModel::assetLinkRoles() {
  return {Qt::DisplayRole, Qt::ToolTipRole, AssetIdRole,
          AssetLinkRole,   CallsignRole,    AssetTypeRole};
}

QList<int> FleetListModel::telemetryRoles() {
  return {LinkStateRole,      ArmedRole,      FlightModeRole,
          BatteryPercentRole, SatellitesRole, RelativeAltitudeRole,
          LastUpdateAgeRole};
}

FleetListModel::FleetListModel(application::fleet::FleetService* service, QObject* parent)
    : QAbstractListModel(parent), service_(service) {
  if (service_ == nullptr) {
    return;
  }

  // Newest first: the service keeps oldest first, so walk it backwards.
  const auto& assets = service_->assets();
  rows_.reserve(assets.size());
  for (auto it = assets.rbegin(); it != assets.rend(); ++it) {
    rows_.push_back((*it)->asset);
  }

  using application::fleet::FleetService;
  connect(service_, &FleetService::assetAdded, this, &FleetListModel::handleAssetAdded);
  connect(service_, &FleetService::assetRemoved, this, &FleetListModel::handleAssetRemoved);
  connect(service_, &FleetService::assetChanged, this, &FleetListModel::handleAssetChanged);
  connect(service_, &FleetService::linkStateChanged, this,
          [this](const QString& assetId, application::fleet::LinkState) {
            const auto changedIndex = indexForAssetId(assetId);
            if (changedIndex.isValid()) {
              emit dataChanged(changedIndex, changedIndex, {LinkStateRole});
            }
          });
  connect(service_, &FleetService::refreshed, this, &FleetListModel::handleRefreshed);
}

int FleetListModel::rowCount(const QModelIndex& parent) const {
  return parent.isValid() ? 0 : static_cast<int>(rows_.size());
}

QVariant FleetListModel::data(const QModelIndex& index, int role) const {
  if (!index.isValid() || index.row() < 0 || index.row() >= static_cast<int>(rows_.size())) {
    return {};
  }

  const auto& asset = rows_[static_cast<std::size_t>(index.row())];
  switch (role) {
  case Qt::DisplayRole:
    return rosterLabel(asset);
  case Qt::ToolTipRole:
    return rosterToolTip(asset);
  case AssetIdRole:
    return asset.id;
  case AssetLinkRole:
    return QVariant::fromValue(asset);
  case CallsignRole:
    return asset.callsign;
  case AssetTypeRole:
    return asset.assetTypeId;
  default:
    break;
  }

  const auto* entry = service_ != nullptr ? service_->find(asset.id) : nullptr;
  if (entry == nullptr) {
    return {};
  }
  if (role == LinkStateRole) {
    return QVariant::fromValue(entry->linkState);
  }
  if (role == LastUpdateAgeRole) {
    const auto age = service_->telemetryAge(*entry);
    return age.has_value() ? QVariant::fromValue(static_cast<qint64>(age->count())) : QVariant();
  }

  const auto telemetry = entry->api != nullptr
                             ? entry->api->latestTelemetry()
                             : std::optional<application::vehicle::TelemetrySnapshot>{};
  if (!telemetry.has_value()) {
    return {};
  }
  switch (role) {
  case ArmedRole:
    return optionalVariant(telemetry->armed);
  case FlightModeRole:
    return telemetry->flightMode.has_value() ? QString::fromStdString(*telemetry->flightMode)
                                             : QVariant();
  case BatteryPercentRole:
    return optionalVariant(telemetry->remainingPercent);
  case SatellitesRole:
    return optionalVariant(telemetry->satellites);
  case RelativeAltitudeRole:
    return optionalVariant(telemetry->relativeAltitudeMeters);
  default:
    return {};
  }
}

QHash<int, QByteArray> FleetListModel::roleNames() const {
  auto names = QAbstractListModel::roleNames();
  names.insert(AssetIdRole, "assetId");
  names.insert(AssetLinkRole, "assetLink");
  names.insert(CallsignRole, "callsign");
  names.insert(AssetTypeRole, "assetType");
  names.insert(LinkStateRole, "linkState");
  names.insert(ArmedRole, "armed");
  names.insert(FlightModeRole, "flightMode");
  names.insert(BatteryPercentRole, "batteryPercent");
  names.insert(SatellitesRole, "satellites");
  names.insert(RelativeAltitudeRole, "relativeAltitude");
  names.insert(LastUpdateAgeRole, "lastUpdateAgeMs");
  return names;
}

std::optional<AssetLink> FleetListModel::assetAt(int row) const {
  if (row < 0 || row >= static_cast<int>(rows_.size())) {
    return std::nullopt;
  }
  return rows_[static_cast<std::size_t>(row)];
}

int FleetListModel::rowForAssetId(const QString& assetId) const {
  if (assetId.isEmpty()) {
    return -1;
  }
  const auto rowIt = std::find_if(rows_.cbegin(), rows_.cend(), [&assetId](const AssetLink& asset) {
    return asset.id == assetId;
  });
  return rowIt != rows_.cend() ? static_cast<int>(std::distance(rows_.cbegin(), rowIt)) : -1;
}

QModelIndex FleetListModel::indexForAssetId(const QString& assetId) const {
  const int row = rowForAssetId(assetId);
  return row >= 0 ? index(row) : QModelIndex();
}

const std::vector<AssetLink>& FleetListModel::assets() const {
  return rows_;
}

bool FleetListModel::isRemovingRows() const {
  return removingRows_;
}

void FleetListModel::handleAssetAdded(const QString& assetId) {
  const auto* entry = service_ != nullptr ? service_->find(assetId) : nullptr;
  if (entry == nullptr || rowForAssetId(assetId) >= 0) {
    return;
  }

  beginInsertRows(QModelIndex(), 0, 0);
  rows_.insert(rows_.begin(), entry->asset);
  endInsertRows();
}

void FleetListModel::handleAssetRemoved(const QString& assetId) {
  const int row = rowForAssetId(assetId);
  if (row < 0) {
    return;
  }

  removingRows_ = true;
  beginRemoveRows(QModelIndex(), row, row);
  rows_.erase(rows_.begin() + row);
  endRemoveRows();
  removingRows_ = false;
}

void FleetListModel::handleAssetChanged(const QString& assetId) {
  const int row = rowForAssetId(assetId);
  const auto* entry = service_ != nullptr ? service_->find(assetId) : nullptr;
  if (row < 0 || entry == nullptr) {
    return;
  }

  rows_[static_cast<std::size_t>(row)] = entry->asset;
  const auto changedIndex = index(row);
  emit dataChanged(changedIndex, changedIndex, assetLinkRoles());
}

void FleetListModel::handleRefreshed() {
  if (rows_.empty()) {
    return;
  }
  emit dataChanged(index(0), index(static_cast<int>(rows_.size()) - 1), telemetryRoles());
}

std::optional<AssetLink> selectedFleetAsset(const QItemSelectionModel* selectionModel) {
  if (selectionModel == nullptr || selectionModel->model() == nullptr) {
    return std::nullopt;
  }
  const auto selectedRows = selectionModel->selectedRows();
  if (selectedRows.isEmpty()) {
    return std::nullopt;
  }
  const auto value = selectedRows.constFirst().data(FleetListModel::AssetLinkRole);
  if (!value.canConvert<AssetLink>()) {
    return std::nullopt;
  }
  return value.value<AssetLink>();
}

} // namespace e2c::ui::models
