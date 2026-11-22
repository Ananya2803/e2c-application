#include "application/fleet/FleetService.h"

#include <algorithm>
#include <utility>

namespace e2c::application::fleet {

namespace {

template <typename Container, typename Predicate>
auto findIn(Container& container, Predicate predicate) {
  return std::find_if(container.begin(), container.end(),
                      [&predicate](const auto& entry) { return predicate(*entry); });
}

} // namespace

QString linkStateName(LinkState state) {
  switch (state) {
  case LinkState::Connecting:
    return QStringLiteral("Connecting");
  case LinkState::Live:
    return QStringLiteral("Live");
  case LinkState::Stale:
    return QStringLiteral("Stale");
  case LinkState::Lost:
    return QStringLiteral("Lost");
  case LinkState::Failed:
    return QStringLiteral("Failed");
  case LinkState::Offline:
    return QStringLiteral("Offline");
  }
  return QString();
}

FleetService::FleetService(QObject* parent) : FleetService(ClockFunction(), parent) {}

FleetService::FleetService(ClockFunction clock, QObject* parent)
    : QObject(parent), clock_(clock ? std::move(clock) : ClockFunction(&Clock::now)) {
  qRegisterMetaType<LinkState>();
}

FleetService::~FleetService() = default;

FleetAsset* FleetService::addAsset(const AssetLink& asset,
                                   std::unique_ptr<vehicle::VehicleCommandApi> api,
                                   std::optional<platform::PlatformRuntimeHandle> platformRuntime) {
  if (asset.id.isEmpty() || isIdInUse(asset.id)) {
    return nullptr;
  }

  auto entry = std::make_unique<FleetAsset>();
  entry->asset = asset;
  entry->api = std::move(api);
  entry->platformRuntime = std::move(platformRuntime);
  entry->linkState = derivedLinkState(*entry);
  auto* added = entry.get();
  assets_.push_back(std::move(entry));
  emit assetAdded(asset.id);
  return added;
}

FleetAsset*
FleetService::beginConnection(const AssetLink& asset,
                              std::unique_ptr<vehicle::VehicleCommandApi> api,
                              std::optional<platform::PlatformRuntimeHandle> platformRuntime) {
  if (asset.id.isEmpty() || isIdInUse(asset.id)) {
    return nullptr;
  }

  auto entry = std::make_unique<FleetAsset>();
  entry->asset = asset;
  entry->api = std::move(api);
  entry->platformRuntime = std::move(platformRuntime);
  entry->linkState = LinkState::Connecting;
  auto* pending = entry.get();
  pending_.push_back(std::move(entry));
  emit linkStateChanged(asset.id, LinkState::Connecting);
  return pending;
}

FleetAsset* FleetService::completeConnection(const QString& assetId) {
  const auto pendingIt =
      findIn(pending_, [&assetId](const FleetAsset& entry) { return entry.asset.id == assetId; });
  if (pendingIt == pending_.end()) {
    return nullptr;
  }

  auto entry = std::move(*pendingIt);
  pending_.erase(pendingIt);
  entry->linkState = LinkState::Live;
  auto* added = entry.get();
  assets_.push_back(std::move(entry));
  emit linkStateChanged(assetId, LinkState::Live);
  emit assetAdded(assetId);
  return added;
}

std::unique_ptr<FleetAsset> FleetService::failConnection(const QString& assetId) {
  const auto pendingIt =
      findIn(pending_, [&assetId](const FleetAsset& entry) { return entry.asset.id == assetId; });
  if (pendingIt == pending_.end()) {
    return nullptr;
  }

  auto entry = std::move(*pendingIt);
  pending_.erase(pendingIt);
  entry->linkState = LinkState::Failed;
  emit linkStateChanged(assetId, LinkState::Failed);
  return entry;
}

std::unique_ptr<FleetAsset> FleetService::removeAsset(const AssetLink& asset) {
  const auto assetIt = findIn(
      assets_, [&asset](const FleetAsset& entry) { return assetLinksMatch(entry.asset, asset); });
  if (assetIt == assets_.end()) {
    return nullptr;
  }

  auto entry = std::move(*assetIt);
  assets_.erase(assetIt);
  emit assetRemoved(entry->asset.id);
  return entry;
}

bool FleetService::updateVideoStream(const QString& assetId, const QString& videoStreamUrl) {
  auto* entry = find(assetId);
  if (entry == nullptr) {
    return false;
  }

  const QString trimmedVideoStreamUrl = videoStreamUrl.trimmed();
  if (entry->asset.videoStreamUrl == trimmedVideoStreamUrl) {
    return true;
  }

  entry->asset.videoStreamUrl = trimmedVideoStreamUrl;
  emit assetChanged(assetId);
  return true;
}

void FleetService::refresh() {
  for (const auto& entry : assets_) {
    setLinkState(*entry, derivedLinkState(*entry));
  }
  emit refreshed();
}

const std::vector<std::unique_ptr<FleetAsset>>& FleetService::assets() const {
  return assets_;
}

const std::vector<std::unique_ptr<FleetAsset>>& FleetService::pendingConnections() const {
  return pending_;
}

std::vector<AssetLink> FleetService::assetLinks() const {
  std::vector<AssetLink> links;
  links.reserve(assets_.size());
  for (const auto& entry : assets_) {
    links.push_back(entry->asset);
  }
  return links;
}

int FleetService::assetCount() const {
  return static_cast<int>(assets_.size());
}

FleetAsset* FleetService::find(const QString& assetId) {
  return const_cast<FleetAsset*>(std::as_const(*this).find(assetId));
}

const FleetAsset* FleetService::find(const QString& assetId) const {
  if (assetId.isEmpty()) {
    return nullptr;
  }
  const auto assetIt =
      findIn(assets_, [&assetId](const FleetAsset& entry) { return entry.asset.id == assetId; });
  return assetIt != assets_.end() ? assetIt->get() : nullptr;
}

FleetAsset* FleetService::find(const AssetLink& asset) {
  return const_cast<FleetAsset*>(std::as_const(*this).find(asset));
}

const FleetAsset* FleetService::find(const AssetLink& asset) const {
  const auto assetIt = findIn(
      assets_, [&asset](const FleetAsset& entry) { return assetLinksMatch(entry.asset, asset); });
  return assetIt != assets_.end() ? assetIt->get() : nullptr;
}

const FleetAsset* FleetService::findPending(const QString& assetId) const {
  const auto pendingIt =
      findIn(pending_, [&assetId](const FleetAsset& entry) { return entry.asset.id == assetId; });
  return pendingIt != pending_.end() ? pendingIt->get() : nullptr;
}

FleetService::Clock::time_point FleetService::now() const {
  return clock_();
}

std::optional<std::chrono::milliseconds> FleetService::telemetryAge(const FleetAsset& asset) const {
  if (asset.api == nullptr) {
    return std::nullopt;
  }
  const auto telemetry = asset.api->latestTelemetry();
  if (!telemetry.has_value() || !telemetry->receivedAt.has_value()) {
    return std::nullopt;
  }
  const auto age =
      std::chrono::duration_cast<std::chrono::milliseconds>(now() - *telemetry->receivedAt);
  return std::max(age, std::chrono::milliseconds::zero());
}

LinkState FleetService::derivedLinkState(const FleetAsset& asset) const {
  if (asset.api == nullptr) {
    return LinkState::Offline;
  }
  if (!asset.api->isConnected()) {
    return LinkState::Lost;
  }
  const auto age = telemetryAge(asset);
  if (!age.has_value() || *age < kStaleAfter) {
    return LinkState::Live;
  }
  return *age < kLostAfter ? LinkState::Stale : LinkState::Lost;
}

void FleetService::setLinkState(FleetAsset& asset, LinkState state) {
  if (asset.linkState == state) {
    return;
  }
  asset.linkState = state;
  emit linkStateChanged(asset.asset.id, state);
}

bool FleetService::isIdInUse(const QString& assetId) const {
  return find(assetId) != nullptr || findPending(assetId) != nullptr;
}

} // namespace e2c::application::fleet
