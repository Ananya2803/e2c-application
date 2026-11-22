#pragma once

#include "application/fleet/AssetLink.h"
#include "application/platform/PlatformRuntimeApi.h"
#include "application/vehicle/VehicleCommandApi.h"

#include <QObject>
#include <QString>

#include <chrono>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

namespace e2c::application::fleet {

// Health of an asset's command link, as tracked by FleetService.
enum class LinkState {
  Connecting, // A connection attempt is in flight; the asset is not on the roster yet.
  Live,       // Connected, and telemetry (if any has arrived) is fresh.
  Stale,      // Connected, but telemetry has not been refreshed for FleetService::kStaleAfter.
  Lost,       // The command client dropped, or telemetry is older than FleetService::kLostAfter.
  Failed,     // The connection attempt was rejected.
  Offline,    // The asset has no command client (for example a UDP or serial roster entry).
};

QString linkStateName(LinkState state);

// One asset known to the fleet: its link description, its command client (null when the asset has
// no command link), the managed platform it runs on (if the UI started one), and its link state.
struct FleetAsset {
  AssetLink asset;
  std::unique_ptr<vehicle::VehicleCommandApi> api;
  std::optional<platform::PlatformRuntimeHandle> platformRuntime;
  LinkState linkState = LinkState::Offline;
};

// Owns every asset the operator has added and every connection attempt still in flight. The UI
// observes it (through ui::models::FleetListModel) instead of keeping its own per-asset copies.
//
// Assets are kept in the order they were added (oldest first). Any number of connections can be
// pending at once; each is keyed by its asset id until completeConnection() or failConnection().
class FleetService : public QObject {
  Q_OBJECT

public:
  using Clock = std::chrono::steady_clock;
  using ClockFunction = std::function<Clock::time_point()>;

  static constexpr std::chrono::milliseconds kStaleAfter{3000};
  static constexpr std::chrono::milliseconds kLostAfter{10000};

  explicit FleetService(QObject* parent = nullptr);
  // `clock` replaces the steady clock used for telemetry age (tests inject a fake one).
  explicit FleetService(ClockFunction clock, QObject* parent = nullptr);
  ~FleetService() override;

  // Adds an asset to the fleet straight away. The asset's id must be set and unique. Its state is
  // Live when `api` is connected, Lost when `api` is disconnected, and Offline without an `api`.
  FleetAsset*
  addAsset(const AssetLink& asset, std::unique_ptr<vehicle::VehicleCommandApi> api = nullptr,
           std::optional<platform::PlatformRuntimeHandle> platformRuntime = std::nullopt);

  // Registers a connection attempt for `asset` (state Connecting). The asset stays out of
  // assets() until completeConnection() moves it in. Returns nullptr if the id is already in use.
  FleetAsset*
  beginConnection(const AssetLink& asset, std::unique_ptr<vehicle::VehicleCommandApi> api,
                  std::optional<platform::PlatformRuntimeHandle> platformRuntime = std::nullopt);
  // Moves a pending connection into the fleet as Live and emits assetAdded.
  FleetAsset* completeConnection(const QString& assetId);
  // Drops a pending connection and hands it back (state Failed) so the caller can clean up.
  std::unique_ptr<FleetAsset> failConnection(const QString& assetId);

  // Removes an asset from the fleet and hands it back so the caller can disconnect it. Emits
  // assetRemoved after the asset is gone. Returns nullptr when no asset matches.
  std::unique_ptr<FleetAsset> removeAsset(const AssetLink& asset);

  // Sets the asset's relay video URL. Returns false when no asset has `assetId`.
  bool updateVideoStream(const QString& assetId, const QString& videoStreamUrl);

  // Re-derives every asset's link state from its command client and telemetry age, emits
  // linkStateChanged for each change, then emits refreshed() so observers can re-read telemetry.
  void refresh();

  const std::vector<std::unique_ptr<FleetAsset>>& assets() const;
  const std::vector<std::unique_ptr<FleetAsset>>& pendingConnections() const;
  std::vector<AssetLink> assetLinks() const;
  int assetCount() const;
  FleetAsset* find(const QString& assetId);
  const FleetAsset* find(const QString& assetId) const;
  FleetAsset* find(const AssetLink& asset);
  const FleetAsset* find(const AssetLink& asset) const;
  const FleetAsset* findPending(const QString& assetId) const;

  Clock::time_point now() const;
  // Time since the asset's latest telemetry arrived, or nullopt before any has.
  std::optional<std::chrono::milliseconds> telemetryAge(const FleetAsset& asset) const;

signals:
  void assetAdded(const QString& assetId);
  void assetRemoved(const QString& assetId);
  void assetChanged(const QString& assetId);
  void linkStateChanged(const QString& assetId, e2c::application::fleet::LinkState state);
  void refreshed();

private:
  LinkState derivedLinkState(const FleetAsset& asset) const;
  void setLinkState(FleetAsset& asset, LinkState state);
  bool isIdInUse(const QString& assetId) const;

  ClockFunction clock_;
  std::vector<std::unique_ptr<FleetAsset>> assets_;
  std::vector<std::unique_ptr<FleetAsset>> pending_;
};

} // namespace e2c::application::fleet

Q_DECLARE_METATYPE(e2c::application::fleet::LinkState)
