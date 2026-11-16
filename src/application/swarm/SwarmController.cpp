#include "application/swarm/SwarmController.h"
#include "application/vehicle/TelemetryNavigation.h"
#include "domain/navigation/GeoMath.h"

#include <QTimer>
#include <QStringList>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace e2c::application::swarm {

namespace {

constexpr auto kTelemetryMaximumAge = std::chrono::seconds(2);
constexpr auto kCommandBatchTimeout = std::chrono::seconds(3);
constexpr auto kRollingGotoRetryDelay = std::chrono::milliseconds(250);
constexpr auto kPreparationTimeout = std::chrono::seconds(60);
constexpr auto kReturnModeGracePeriod = std::chrono::seconds(5);
constexpr auto kReturnNoProgressTimeout = std::chrono::seconds(30);
constexpr double kAltitudeToleranceMeters = 2.0;
constexpr int kRequiredStableAltitudeSamples = 3;
constexpr int kRequiredStableDestinationSamples = 3;
constexpr double kProgressImprovementMeters = 0.5;
constexpr double kAirborneAltitudeMeters = 1.0;
constexpr double kTickSeconds = 0.5;
constexpr int kRollingGotoMaximumAttempts = 3;

QString qString(const std::string& value) {
  return QString::fromStdString(value);
}

std::string stdString(const QString& value) {
  return value.toStdString();
}

bool validPosition(const vehicle::TelemetrySnapshot& telemetry) {
  return telemetry.latitudeDeg.has_value() && telemetry.longitudeDeg.has_value() &&
         std::isfinite(*telemetry.latitudeDeg) && std::isfinite(*telemetry.longitudeDeg) &&
         *telemetry.latitudeDeg >= -90.0 && *telemetry.latitudeDeg <= 90.0 &&
         *telemetry.longitudeDeg >= -180.0 && *telemetry.longitudeDeg <= 180.0;
}

bool validHomePosition(const vehicle::TelemetrySnapshot& telemetry) {
  return telemetry.homeLatitudeDeg.has_value() && telemetry.homeLongitudeDeg.has_value() &&
         std::isfinite(*telemetry.homeLatitudeDeg) && std::isfinite(*telemetry.homeLongitudeDeg) &&
         *telemetry.homeLatitudeDeg >= -90.0 && *telemetry.homeLatitudeDeg <= 90.0 &&
         *telemetry.homeLongitudeDeg >= -180.0 && *telemetry.homeLongitudeDeg <= 180.0 &&
         (!telemetry.homeValid.has_value() || *telemetry.homeValid);
}

bool isReturnOrLandingMode(const std::string& flightMode) {
  const QString mode = QString::fromStdString(flightMode).trimmed().toUpper();
  return mode.contains("RTL") || mode.contains("RETURN") || mode.contains("LAND");
}

QString assetLabel(const SwarmAssetHandle& asset) {
  return asset.callsign.trimmed().isEmpty() ? asset.id : asset.callsign;
}

} // namespace

struct SwarmController::Runtime {
  struct MotionSample {
    domain::navigation::GeoPoint position;
    std::chrono::steady_clock::time_point receivedAt;
    domain::swarm::Vector2 velocity;
  };

  domain::swarm::SwarmDefinition definition;
  domain::swarm::SwarmRunState state = domain::swarm::SwarmRunState::Ready;
  QString statusMessage;
  QString lastError;
  std::uint64_t generation = 0;
  std::chrono::steady_clock::time_point preparationDeadline;
  std::chrono::steady_clock::time_point batchStartedAt;
  int batchPending = 0;
  bool directCommandPending = false;
  bool altitudeCommandsAccepted = false;
  bool startBoidsAfterPreparation = true;
  QHash<QString, int> altitudeStableSamples;
  QHash<QString, std::chrono::steady_clock::time_point> lastAltitudeSamples;
  QSet<QString> newlyArmed;
  QSet<QString> newlyTakenOff;
  QSet<QString> rollbackAwaitingLanding;
  QSet<QString> rollbackAwaitingDisarm;
  domain::swarm::SwarmRunState rollbackFinalState = domain::swarm::SwarmRunState::Faulted;
  domain::swarm::SwarmRunState holdIntendedState = domain::swarm::SwarmRunState::Ready;
  std::uint64_t rollbackGeneration = 0;
  std::chrono::steady_clock::time_point rollbackDeadline;
  QHash<QString, MotionSample> motionSamples;
  std::chrono::steady_clock::time_point runningLastProgressAt;
  std::chrono::steady_clock::time_point lastDestinationSampleAt;
  double runningBestProgressMetric = std::numeric_limits<double>::infinity();
  int stableDestinationSamples = 0;
  std::chrono::steady_clock::time_point returningStartedAt;
  std::chrono::steady_clock::time_point returningLastProgressAt;
  double returningBestProgressMetric = std::numeric_limits<double>::infinity();
};

SwarmController::SwarmController(AssetLookup assetLookup, QObject* parent)
    : QObject(parent), assetLookup_(std::move(assetLookup)) {
  timer_ = new QTimer(this);
  timer_->setInterval(500);
  connect(timer_, &QTimer::timeout, this, &SwarmController::onTick);
}

std::shared_ptr<SwarmController::Runtime> SwarmController::runtime(const QString& groupId) const {
  return runtimes_.value(groupId);
}

bool SwarmController::validateDefinition(const domain::swarm::SwarmDefinition& definition,
                                         QString* error) const {
  const auto reject = [error](const QString& message) {
    if (error != nullptr) {
      *error = message;
    }
    return false;
  };
  if (qString(definition.name).trimmed().isEmpty()) {
    return reject("Enter a swarm group name.");
  }
  if (definition.memberAssetIds.size() < 3) {
    return reject("Select at least three assets.");
  }
  if (definition.assetTypeId != "uav" && definition.assetTypeId != "usv") {
    return reject("Only UAV and USV swarm groups are supported.");
  }
  if (!std::isfinite(definition.config.separationDistanceMeters) ||
      definition.config.separationDistanceMeters <= 0.0 ||
      !std::isfinite(definition.config.maximumSpeedMetersPerSecond) ||
      definition.config.maximumSpeedMetersPerSecond <= 0.0) {
    return reject("Enter valid separation and speed values.");
  }

  QSet<QString> uniqueIds;
  for (const auto& memberId : definition.memberAssetIds) {
    const QString memberIdString = qString(memberId);
    if (memberId.empty() || uniqueIds.contains(memberIdString)) {
      return reject("Swarm members must be unique.");
    }
    uniqueIds.insert(memberIdString);
    const auto asset = assetLookup_(memberIdString);
    if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
      return reject(QString("Asset %1 does not have a live command link.").arg(memberIdString));
    }
    if (asset->assetTypeId != qString(definition.assetTypeId)) {
      return reject("All swarm members must have the same asset type.");
    }
    if (!activeGroupForAsset(memberIdString).isEmpty()) {
      return reject(QString("%1 already belongs to another swarm group.").arg(assetLabel(*asset)));
    }
  }

  for (const auto& existing : runtimes_) {
    if (qString(existing->definition.name).compare(qString(definition.name), Qt::CaseInsensitive) ==
        0) {
      return reject("Swarm group names must be unique.");
    }
  }
  return true;
}

bool SwarmController::createGroup(const domain::swarm::SwarmDefinition& definition,
                                  QString* error) {
  if (!validateDefinition(definition, error)) {
    return false;
  }

  auto value = definition;
  if (value.id.empty()) {
    value.id = stdString(QUuid::createUuid().toString(QUuid::WithoutBraces));
  }
  const QString groupId = qString(value.id);
  if (runtimes_.contains(groupId)) {
    if (error != nullptr) {
      *error = "A swarm group with this identifier already exists.";
    }
    return false;
  }
  auto valueRuntime = std::make_shared<Runtime>();
  valueRuntime->definition = std::move(value);
  runtimes_.insert(groupId, valueRuntime);
  emit groupsChanged();
  notify(valueRuntime);
  return true;
}

bool SwarmController::deleteGroup(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = "Stop the swarm group before deleting it.";
    }
    return false;
  }
  runtimes_.remove(groupId);
  emit groupsChanged();
  updateTimerActivity();
  return true;
}

bool SwarmController::updateConfiguration(const QString& groupId, double separationMeters,
                                          double maximumSpeedMetersPerSecond, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = value == nullptr ? "The swarm group no longer exists."
                                : "Stop the swarm before changing its configuration.";
    }
    return false;
  }
  if (!std::isfinite(separationMeters) || separationMeters <= 0.0 ||
      !std::isfinite(maximumSpeedMetersPerSecond) || maximumSpeedMetersPerSecond <= 0.0) {
    if (error != nullptr) {
      *error = "Enter valid separation and speed values.";
    }
    return false;
  }
  value->definition.config.separationDistanceMeters = separationMeters;
  value->definition.config.maximumSpeedMetersPerSecond = maximumSpeedMetersPerSecond;
  notify(value);
  return true;
}

bool SwarmController::setDestination(const QString& groupId,
                                     const domain::navigation::GeoPoint& destination,
                                     std::optional<double> commonRelativeAltitudeMeters,
                                     QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = value == nullptr ? "The swarm group no longer exists."
                                : "Stop the swarm before changing its destination.";
    }
    return false;
  }
  if (!std::isfinite(destination.latitude) || !std::isfinite(destination.longitude) ||
      destination.latitude < -90.0 || destination.latitude > 90.0 ||
      destination.longitude < -180.0 || destination.longitude > 180.0) {
    if (error != nullptr) {
      *error = "Choose a valid map destination.";
    }
    return false;
  }
  if (value->definition.assetTypeId == "uav") {
    if (!commonRelativeAltitudeMeters.has_value() ||
        !std::isfinite(*commonRelativeAltitudeMeters)) {
      if (error != nullptr) {
        *error = "Enter a valid altitude above home for the UAV swarm.";
      }
      return false;
    }
    if (*commonRelativeAltitudeMeters < domain::swarm::kMinimumUavRelativeAltitudeMeters) {
      if (error != nullptr) {
        *error = QString("Swarm altitude must be at least %1 m above home.")
                     .arg(domain::swarm::kMinimumUavRelativeAltitudeMeters, 0, 'f', 0);
      }
      return false;
    }
  }

  value->definition.destination = destination;
  value->definition.commonRelativeAltitudeMeters = commonRelativeAltitudeMeters;
  value->state = domain::swarm::SwarmRunState::Ready;
  value->statusMessage = "Destination configured.";
  value->lastError.clear();
  notify(value);
  return true;
}

std::vector<domain::swarm::SwarmDefinition> SwarmController::groups() const {
  std::vector<domain::swarm::SwarmDefinition> values;
  values.reserve(runtimes_.size());
  for (const auto& value : runtimes_) {
    values.push_back(value->definition);
  }
  std::sort(values.begin(), values.end(),
            [](const auto& lhs, const auto& rhs) { return lhs.name < rhs.name; });
  return values;
}

std::optional<domain::swarm::SwarmDefinition> SwarmController::group(const QString& groupId) const {
  const auto value = runtime(groupId);
  return value != nullptr ? std::optional(value->definition) : std::nullopt;
}

domain::swarm::SwarmRunState SwarmController::state(const QString& groupId) const {
  const auto value = runtime(groupId);
  return value != nullptr ? value->state : domain::swarm::SwarmRunState::Faulted;
}

QString SwarmController::lastError(const QString& groupId) const {
  const auto value = runtime(groupId);
  return value != nullptr ? value->lastError : QString("The swarm group no longer exists.");
}

QString SwarmController::statusMessage(const QString& groupId) const {
  const auto value = runtime(groupId);
  return value != nullptr ? value->statusMessage : QString();
}

QString SwarmController::activeGroupForAsset(const QString& assetId) const {
  const std::string memberId = stdString(assetId);
  for (const auto& value : runtimes_) {
    if (std::find(value->definition.memberAssetIds.begin(), value->definition.memberAssetIds.end(),
                  memberId) != value->definition.memberAssetIds.end()) {
      return qString(value->definition.id);
    }
  }
  return {};
}

bool SwarmController::isAssetControlled(const QString& assetId) const {
  return !activeGroupForAsset(assetId).isEmpty();
}

std::optional<vehicle::TelemetrySnapshot> SwarmController::freshTelemetry(const QString& assetId,
                                                                          QString* error) const {
  const auto asset = assetLookup_(assetId);
  if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
    if (error != nullptr) {
      *error = QString("Asset %1 is disconnected.").arg(assetId);
    }
    return std::nullopt;
  }
  return freshTelemetry(*asset, error);
}

std::optional<vehicle::TelemetrySnapshot>
SwarmController::freshTelemetry(const SwarmAssetHandle& asset, QString* error) const {
  if (asset.api == nullptr || !asset.api->isConnected()) {
    if (error != nullptr) {
      *error = QString("Asset %1 is disconnected.").arg(assetLabel(asset));
    }
    return std::nullopt;
  }
  const auto telemetry = asset.api->latestTelemetry();
  if (!telemetry.has_value() || !telemetry->receivedAt.has_value() ||
      std::chrono::steady_clock::now() - *telemetry->receivedAt > kTelemetryMaximumAge) {
    if (error != nullptr) {
      *error = QString("Telemetry for %1 is unavailable or stale.").arg(assetLabel(asset));
    }
    return std::nullopt;
  }
  if (!validPosition(*telemetry)) {
    if (error != nullptr) {
      *error = QString("Telemetry for %1 has no valid position.").arg(assetLabel(asset));
    }
    return std::nullopt;
  }
  if (telemetry->gpsFixType.has_value() && *telemetry->gpsFixType < 3) {
    if (error != nullptr) {
      *error = QString("%1 does not have a 3D GPS fix.").arg(assetLabel(asset));
    }
    return std::nullopt;
  }
  return telemetry;
}

bool SwarmController::validateStart(const Runtime& value, QString* error) const {
  if (!value.definition.destination.has_value()) {
    if (error != nullptr) {
      *error = "Set a map destination before starting the swarm.";
    }
    return false;
  }
  if (value.definition.memberAssetIds.size() < 3) {
    if (error != nullptr) {
      *error = "The swarm no longer has at least three members.";
    }
    return false;
  }
  for (const auto& assetId : value.definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    QString telemetryError;
    const auto telemetry = freshTelemetry(assetIdString, &telemetryError);
    if (!telemetry.has_value()) {
      if (error != nullptr) {
        *error = telemetryError;
      }
      return false;
    }
    if (!telemetry->armed.has_value()) {
      if (error != nullptr) {
        *error = QString("Armed state for %1 is unavailable.").arg(assetIdString);
      }
      return false;
    }
    if (value.definition.assetTypeId == "uav") {
      if (!value.definition.commonRelativeAltitudeMeters.has_value() ||
          !std::isfinite(*value.definition.commonRelativeAltitudeMeters) ||
          *value.definition.commonRelativeAltitudeMeters <
              domain::swarm::kMinimumUavRelativeAltitudeMeters) {
        if (error != nullptr) {
          *error = QString("Swarm altitude must be at least %1 m above home.")
                       .arg(domain::swarm::kMinimumUavRelativeAltitudeMeters, 0, 'f', 0);
        }
        return false;
      }
      const auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
      if (!relativeAltitude.has_value() || !std::isfinite(*relativeAltitude)) {
        if (error != nullptr) {
          *error = QString("Relative altitude for %1 is unavailable.").arg(assetIdString);
        }
        return false;
      }
    }
  }
  return true;
}

bool SwarmController::start(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = value == nullptr ? "The swarm group no longer exists."
                                : "The swarm group is already active.";
    }
    return false;
  }
  if (!validateStart(*value, error)) {
    return false;
  }

  ++value->generation;
  value->state = domain::swarm::SwarmRunState::Preparing;
  value->statusMessage = "Validating members and preparing the swarm.";
  value->lastError.clear();
  value->newlyArmed.clear();
  value->newlyTakenOff.clear();
  value->altitudeStableSamples.clear();
  value->lastAltitudeSamples.clear();
  value->altitudeCommandsAccepted = false;
  value->startBoidsAfterPreparation = true;
  value->preparationDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  notify(value);
  beginArmStage(value);
  return true;
}

bool SwarmController::arm(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = "Stop the swarm before arming it.";
    }
    return false;
  }

  std::vector<SwarmAssetHandle> members;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(qString(assetId));
    QString telemetryError;
    const auto telemetry =
        asset.has_value() ? freshTelemetry(*asset, &telemetryError) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value() || !telemetry->armed.has_value()) {
      if (error != nullptr) {
        *error = telemetryError.isEmpty()
                     ? QString("Armed state for %1 is unavailable.").arg(qString(assetId))
                     : telemetryError;
      }
      return false;
    }
    if (!*telemetry->armed) {
      members.push_back(*asset);
    }
  }

  return dispatchGroupCommand(
      value, "Arm", members,
      [this](const SwarmAssetHandle& member, vehicle::CommandCallback callback) {
        member.api->armAsync(false, this, std::move(callback));
      },
      domain::swarm::SwarmRunState::Ready, error);
}

bool SwarmController::takeoff(const QString& groupId, double commonRelativeAltitudeMeters,
                              QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (value->definition.assetTypeId != "uav") {
    if (error != nullptr) {
      *error = "Takeoff is available only for UAV swarm groups.";
    }
    return false;
  }
  if (domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = "Stop the swarm before commanding takeoff.";
    }
    return false;
  }
  if (!std::isfinite(commonRelativeAltitudeMeters) ||
      commonRelativeAltitudeMeters < domain::swarm::kMinimumUavRelativeAltitudeMeters) {
    if (error != nullptr) {
      *error = QString("Swarm altitude must be at least %1 m above home.")
                   .arg(domain::swarm::kMinimumUavRelativeAltitudeMeters, 0, 'f', 0);
    }
    return false;
  }

  for (const auto& assetId : value->definition.memberAssetIds) {
    QString telemetryError;
    const auto telemetry = freshTelemetry(qString(assetId), &telemetryError);
    if (!telemetry.has_value()) {
      if (error != nullptr) {
        *error = telemetryError;
      }
      return false;
    }
    if (!telemetry->armed.has_value()) {
      if (error != nullptr) {
        *error = QString("Armed state for %1 is unavailable.").arg(qString(assetId));
      }
      return false;
    }
    const auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
    if (!relativeAltitude.has_value() || !std::isfinite(*relativeAltitude)) {
      if (error != nullptr) {
        *error = QString("Relative altitude for %1 is unavailable.").arg(qString(assetId));
      }
      return false;
    }
  }

  value->definition.commonRelativeAltitudeMeters = commonRelativeAltitudeMeters;
  ++value->generation;
  value->state = domain::swarm::SwarmRunState::Preparing;
  value->statusMessage = "Arming members and climbing to the common altitude.";
  value->lastError.clear();
  value->newlyArmed.clear();
  value->newlyTakenOff.clear();
  value->altitudeStableSamples.clear();
  value->lastAltitudeSamples.clear();
  value->altitudeCommandsAccepted = false;
  value->startBoidsAfterPreparation = false;
  value->preparationDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  notify(value);
  beginArmStage(value);
  return true;
}

bool SwarmController::land(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (value->definition.assetTypeId != "uav") {
    if (error != nullptr) {
      *error = "Land is available only for UAV swarm groups.";
    }
    return false;
  }
  if (value->state == domain::swarm::SwarmRunState::Preparing ||
      (value->state == domain::swarm::SwarmRunState::Holding &&
       (value->rollbackGeneration == value->generation || value->directCommandPending))) {
    if (error != nullptr) {
      *error = "Another swarm command, preparation, or rollback is still in progress.";
    }
    return false;
  }

  std::vector<SwarmAssetHandle> members;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(qString(assetId));
    QString telemetryError;
    const auto telemetry =
        asset.has_value() ? freshTelemetry(*asset, &telemetryError) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value()) {
      if (error != nullptr) {
        *error = telemetryError;
      }
      return false;
    }
    members.push_back(*asset);
  }
  return dispatchGroupCommand(
      value, "Land", members,
      [this](const SwarmAssetHandle& member, vehicle::CommandCallback callback) {
        member.api->setLandModeAsync(this, std::move(callback));
      },
      domain::swarm::SwarmRunState::Ready, error);
}

bool SwarmController::disarm(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = "Stop the swarm before disarming it.";
    }
    return false;
  }

  std::vector<SwarmAssetHandle> members;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(qString(assetId));
    QString telemetryError;
    const auto telemetry =
        asset.has_value() ? freshTelemetry(*asset, &telemetryError) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value() || !telemetry->armed.has_value()) {
      if (error != nullptr) {
        *error = telemetryError.isEmpty()
                     ? QString("Armed state for %1 is unavailable.").arg(qString(assetId))
                     : telemetryError;
      }
      return false;
    }
    if (value->definition.assetTypeId == "uav") {
      const auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
      if (!relativeAltitude.has_value() || *relativeAltitude >= kAirborneAltitudeMeters) {
        if (error != nullptr) {
          *error = QString("%1 must be safely landed before disarming.").arg(assetLabel(*asset));
        }
        return false;
      }
    }
    if (*telemetry->armed) {
      members.push_back(*asset);
    }
  }

  return dispatchGroupCommand(
      value, "Disarm", members,
      [this](const SwarmAssetHandle& member, vehicle::CommandCallback callback) {
        member.api->disarmAsync(false, this, std::move(callback));
      },
      domain::swarm::SwarmRunState::Ready, error);
}

bool SwarmController::configureAndStart(const QString& groupId, double separationMeters,
                                        double maximumSpeedMetersPerSecond,
                                        const domain::navigation::GeoPoint& destination,
                                        std::optional<double> commonRelativeAltitudeMeters,
                                        QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || domain::swarm::isActiveSwarmState(value->state)) {
    if (error != nullptr) {
      *error = value == nullptr ? "The swarm group no longer exists."
                                : "The swarm group is already active.";
    }
    return false;
  }

  const auto previousDefinition = value->definition;
  if (!updateConfiguration(groupId, separationMeters, maximumSpeedMetersPerSecond, error) ||
      !setDestination(groupId, destination, commonRelativeAltitudeMeters, error) ||
      !start(groupId, error)) {
    value->definition = previousDefinition;
    notify(value);
    return false;
  }
  return true;
}

void SwarmController::beginArmStage(const std::shared_ptr<Runtime>& value) {
  const std::uint64_t generation = value->generation;
  std::vector<SwarmAssetHandle> assetsToArm;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    QString error;
    const auto telemetry = asset.has_value() ? freshTelemetry(*asset, &error) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value() || !telemetry->armed.has_value()) {
      beginPreparationRollback(
          value, error.isEmpty()
                     ? QString("Armed state for %1 became unavailable.").arg(assetIdString)
                     : error);
      return;
    }
    if (!*telemetry->armed) {
      assetsToArm.push_back(*asset);
    }
  }
  if (assetsToArm.empty()) {
    beginAltitudeStage(value);
    return;
  }

  auto pending = std::make_shared<int>(static_cast<int>(assetsToArm.size()));
  auto failed = std::make_shared<bool>(false);
  for (const auto& asset : assetsToArm) {
    if (value->generation != generation || *failed) {
      break;
    }
    value->newlyArmed.insert(asset.id);
    asset.api->armAsync(
        false, this,
        [this, value, generation, pending, failed,
         label = assetLabel(asset)](vehicle::CommandResult result) {
          if (value->generation != generation || *failed) {
            return;
          }
          if (!result.accepted) {
            *failed = true;
            beginPreparationRollback(
                value,
                QString("Failed to arm %1: %2").arg(label, QString::fromStdString(result.message)));
            return;
          }
          --*pending;
          if (*pending == 0) {
            beginAltitudeStage(value);
          }
        });
  }
}

void SwarmController::beginAltitudeStage(const std::shared_ptr<Runtime>& value) {
  if (value->definition.assetTypeId != "uav") {
    beginRunning(value);
    return;
  }

  struct AltitudeCommand {
    SwarmAssetHandle asset;
    vehicle::TelemetrySnapshot telemetry;
    double relativeTarget = 0.0;
    bool wasAirborne = false;
  };
  std::vector<AltitudeCommand> commands;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    QString error;
    const auto telemetry = asset.has_value() ? freshTelemetry(*asset, &error) : std::nullopt;
    const auto relativeTarget = value->definition.commonRelativeAltitudeMeters;
    const auto currentRelative =
        telemetry.has_value() ? vehicle::relativeAltitudeMeters(*telemetry) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value() || !relativeTarget.has_value() ||
        !currentRelative.has_value()) {
      beginPreparationRollback(
          value, error.isEmpty() ? "UAV telemetry became unavailable during preparation." : error);
      return;
    }
    const bool wasAirborne = *currentRelative >= kAirborneAltitudeMeters;
    commands.push_back({*asset, *telemetry, *relativeTarget, wasAirborne});
  }

  const std::uint64_t generation = value->generation;
  auto pending = std::make_shared<int>(static_cast<int>(commands.size()));
  auto failed = std::make_shared<bool>(false);
  for (const auto& command : commands) {
    if (value->generation != generation || *failed) {
      break;
    }
    const auto callback = [this, value, generation, pending, failed,
                           label = assetLabel(command.asset)](vehicle::CommandResult result) {
      if (value->generation != generation || *failed) {
        return;
      }
      if (!result.accepted) {
        *failed = true;
        beginPreparationRollback(
            value,
            QString("Failed to prepare %1: %2").arg(label, QString::fromStdString(result.message)));
        return;
      }
      --*pending;
      if (*pending == 0) {
        value->altitudeCommandsAccepted = true;
      }
    };
    if (command.wasAirborne) {
      command.asset.api->gotoLocationAsync(
          {*command.telemetry.latitudeDeg, *command.telemetry.longitudeDeg, command.relativeTarget},
          this, callback);
    } else {
      value->newlyTakenOff.insert(command.asset.id);
      command.asset.api->takeoffAsync(command.relativeTarget, this, callback);
    }
  }
}

void SwarmController::checkPreparation(const std::shared_ptr<Runtime>& value) {
  if (std::chrono::steady_clock::now() > value->preparationDeadline) {
    beginPreparationRollback(value, "Swarm preparation timed out.");
    return;
  }
  if (!value->altitudeCommandsAccepted) {
    return;
  }

  bool allStable = true;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    QString error;
    const auto telemetry = freshTelemetry(assetIdString, &error);
    const auto altitude =
        telemetry.has_value() ? vehicle::relativeAltitudeMeters(*telemetry) : std::nullopt;
    if (!telemetry.has_value() || !altitude.has_value()) {
      beginPreparationRollback(value,
                               error.isEmpty() ? "UAV altitude telemetry is unavailable." : error);
      return;
    }
    const auto receivedAt = *telemetry->receivedAt;
    const bool isNewSample = !value->lastAltitudeSamples.contains(assetIdString) ||
                             receivedAt > value->lastAltitudeSamples.value(assetIdString);
    if (isNewSample) {
      value->lastAltitudeSamples[assetIdString] = receivedAt;
      if (std::abs(*altitude - *value->definition.commonRelativeAltitudeMeters) <=
          kAltitudeToleranceMeters) {
        value->altitudeStableSamples[assetIdString] += 1;
      } else {
        value->altitudeStableSamples[assetIdString] = 0;
      }
    }
    allStable = allStable &&
                value->altitudeStableSamples.value(assetIdString) >= kRequiredStableAltitudeSamples;
  }
  if (allStable) {
    if (value->startBoidsAfterPreparation) {
      beginRunning(value);
    } else {
      hold(value, domain::swarm::SwarmRunState::Ready, "Takeoff altitude reached.");
    }
  }
}

void SwarmController::beginRunning(const std::shared_ptr<Runtime>& value) {
  const auto now = std::chrono::steady_clock::now();
  value->state = domain::swarm::SwarmRunState::Running;
  value->statusMessage = "Boids guidance is active.";
  value->batchPending = 0;
  value->motionSamples.clear();
  value->runningLastProgressAt = now;
  value->lastDestinationSampleAt = {};
  value->runningBestProgressMetric = std::numeric_limits<double>::infinity();
  value->stableDestinationSamples = 0;
  notify(value);
  tickRunning(value);
}

void SwarmController::tickRunning(const std::shared_ptr<Runtime>& value) {
  const auto now = std::chrono::steady_clock::now();
  if (value->batchPending > 0) {
    if (now - value->batchStartedAt > kCommandBatchTimeout) {
      fail(value, "A rolling goto command batch timed out.");
    }
    return;
  }

  struct ResolvedMember {
    SwarmAssetHandle asset;
  };
  std::vector<ResolvedMember> members;
  members.reserve(value->definition.memberAssetIds.size());
  std::vector<domain::swarm::BoidState> states;
  states.reserve(value->definition.memberAssetIds.size());
  std::optional<std::chrono::steady_clock::time_point> completeGroupSampleAt;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    QString error;
    const auto telemetry = asset.has_value() ? freshTelemetry(*asset, &error) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value()) {
      fail(value, error.isEmpty() ? QString("Asset %1 disconnected.").arg(assetIdString) : error);
      return;
    }
    if (!completeGroupSampleAt.has_value() || *telemetry->receivedAt < *completeGroupSampleAt) {
      completeGroupSampleAt = *telemetry->receivedAt;
    }

    domain::swarm::Vector2 velocity;
    if (telemetry->xVelocityMetersPerSecond.has_value() &&
        telemetry->yVelocityMetersPerSecond.has_value() &&
        std::isfinite(*telemetry->xVelocityMetersPerSecond) &&
        std::isfinite(*telemetry->yVelocityMetersPerSecond)) {
      velocity.north = *telemetry->xVelocityMetersPerSecond;
      velocity.east = *telemetry->yVelocityMetersPerSecond;
      value->motionSamples[assetIdString] = {
          {*telemetry->latitudeDeg, *telemetry->longitudeDeg, 0.0},
          *telemetry->receivedAt,
          velocity};
    } else if (value->motionSamples.contains(assetIdString)) {
      const auto previous = value->motionSamples.value(assetIdString);
      if (*telemetry->receivedAt > previous.receivedAt) {
        const double elapsed =
            std::chrono::duration<double>(*telemetry->receivedAt - previous.receivedAt).count();
        const auto offset = domain::swarm::projectToLocalMeters(
            {*telemetry->latitudeDeg, *telemetry->longitudeDeg, 0.0}, previous.position);
        if (elapsed > 0.0) {
          velocity = {offset.east / elapsed, offset.north / elapsed};
        }
        value->motionSamples[assetIdString] = {
            {*telemetry->latitudeDeg, *telemetry->longitudeDeg, 0.0},
            *telemetry->receivedAt,
            velocity};
      } else {
        velocity = previous.velocity;
      }
    } else {
      value->motionSamples[assetIdString] = {
          {*telemetry->latitudeDeg, *telemetry->longitudeDeg, 0.0},
          *telemetry->receivedAt,
          velocity};
    }

    double targetAltitude = 0.0;
    if (value->definition.assetTypeId == "uav") {
      if (!value->definition.commonRelativeAltitudeMeters.has_value() ||
          !std::isfinite(*value->definition.commonRelativeAltitudeMeters)) {
        fail(value, "The configured relative swarm altitude is unavailable.");
        return;
      }
      targetAltitude = *value->definition.commonRelativeAltitudeMeters;
    }
    states.push_back(
        {assetId, {*telemetry->latitudeDeg, *telemetry->longitudeDeg, targetAltitude}, velocity});
    members.push_back({*asset});
  }

  const double centroidDistance =
      domain::swarm::swarmCentroidDistanceMeters(states, *value->definition.destination);
  const double maximumSwarmRadius = domain::swarm::swarmMaximumRadiusMeters(states);
  const bool formationRejoined =
      maximumSwarmRadius <= value->definition.config.neighborRadiusMeters();
  const bool hasNewCompleteGroupSample =
      completeGroupSampleAt.has_value() && *completeGroupSampleAt > value->lastDestinationSampleAt;
  if (hasNewCompleteGroupSample) {
    value->lastDestinationSampleAt = *completeGroupSampleAt;
    value->stableDestinationSamples =
        centroidDistance <= value->definition.config.destinationCentroidToleranceMeters &&
                formationRejoined
            ? value->stableDestinationSamples + 1
            : 0;
  }
  if (value->stableDestinationSamples >= kRequiredStableDestinationSamples) {
    hold(value, domain::swarm::SwarmRunState::Completed,
         "Destination reached by swarm centroid. Holding formation position and altitude.");
    return;
  }

  const double progressMetric =
      centroidDistance +
      std::max(0.0, maximumSwarmRadius - value->definition.config.neighborRadiusMeters());
  if (progressMetric + kProgressImprovementMeters < value->runningBestProgressMetric) {
    value->runningBestProgressMetric = progressMetric;
    value->runningLastProgressAt = now;
  }
  const double secondsWithoutProgress =
      std::chrono::duration<double>(now - value->runningLastProgressAt).count();
  if (secondsWithoutProgress > value->definition.config.runningNoProgressTimeoutSeconds) {
    fail(value, QString("Swarm centroid made no measurable progress for %1 seconds; "
                        "holding the group for operator review.")
                    .arg(value->definition.config.runningNoProgressTimeoutSeconds, 0, 'f', 0));
    return;
  }

  QString nextStatus;
  if (!formationRejoined) {
    nextStatus = QString("Boids guidance active; rejoining formation outlier (%1 m swarm radius).")
                     .arg(maximumSwarmRadius, 0, 'f', 1);
  } else if (centroidDistance <= value->definition.config.destinationCentroidToleranceMeters) {
    nextStatus = QString("Centering swarm at destination: confirmation sample %1 of %2.")
                     .arg(value->stableDestinationSamples)
                     .arg(kRequiredStableDestinationSamples);
  } else {
    nextStatus = QString("Boids guidance active; centroid is %1 m from destination.")
                     .arg(centroidDistance, 0, 'f', 1);
  }
  if (value->statusMessage != nextStatus) {
    value->statusMessage = nextStatus;
    notify(value);
  }

  // The controller timer can run faster than vehicle position telemetry. Re-sending a target
  // derived from the same group snapshot only adds command pressure and can make slower members
  // report Busy/Temporarily Rejected. Wait until every member has contributed a newer sample.
  if (!hasNewCompleteGroupSample) {
    return;
  }

  const auto targets = domain::swarm::computeBoidTargets(states, *value->definition.destination,
                                                         value->definition.config, kTickSeconds);
  if (targets.size() != states.size()) {
    fail(value, "The boids solver could not produce a complete target batch.");
    return;
  }

  const std::uint64_t generation = value->generation;
  value->batchPending = static_cast<int>(targets.size());
  value->batchStartedAt = now;
  for (std::size_t index = 0; index < targets.size(); ++index) {
    if (value->generation != generation || value->state != domain::swarm::SwarmRunState::Running) {
      break;
    }
    const auto& target = targets[index];
    const auto& member = members[index];
    dispatchRollingGoto(value, generation, member.asset, target.location, 1);
  }
}

void SwarmController::dispatchRollingGoto(const std::shared_ptr<Runtime>& value,
                                          std::uint64_t generation, const SwarmAssetHandle& member,
                                          const domain::navigation::GeoPoint& target, int attempt) {
  if (value->generation != generation || value->state != domain::swarm::SwarmRunState::Running) {
    return;
  }

  member.api->gotoLocationAsync(
      target, this,
      [this, value, generation, member, target, attempt](vehicle::CommandResult result) {
        if (value->generation != generation ||
            value->state != domain::swarm::SwarmRunState::Running) {
          return;
        }
        if (result.accepted) {
          --value->batchPending;
          return;
        }

        if (attempt >= kRollingGotoMaximumAttempts) {
          fail(value, QString("Rolling goto was rejected by %1 after %2 attempts: %3")
                          .arg(assetLabel(member))
                          .arg(attempt)
                          .arg(QString::fromStdString(result.message)));
          return;
        }

        QTimer::singleShot(kRollingGotoRetryDelay, this,
                           [this, value, generation, member, target, attempt]() {
                             dispatchRollingGoto(value, generation, member, target, attempt + 1);
                           });
      });
}

bool SwarmController::dispatchGroupCommand(
    const std::shared_ptr<Runtime>& value, const QString& commandName,
    const std::vector<SwarmAssetHandle>& members,
    const std::function<void(const SwarmAssetHandle&, vehicle::CommandCallback)>& dispatch,
    domain::swarm::SwarmRunState finalState, QString* error) {
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }

  ++value->generation;
  const std::uint64_t generation = value->generation;
  value->state = domain::swarm::SwarmRunState::Holding;
  value->statusMessage = QString("%1 command in progress.").arg(commandName);
  value->lastError.clear();
  value->holdIntendedState = finalState;
  value->batchPending = static_cast<int>(members.size());
  value->batchStartedAt = std::chrono::steady_clock::now();
  value->directCommandPending = !members.empty();
  value->rollbackGeneration = 0;
  value->rollbackAwaitingLanding.clear();
  value->rollbackAwaitingDisarm.clear();
  notify(value);

  if (members.empty()) {
    value->state = finalState;
    notify(value);
    return true;
  }

  for (const auto& member : members) {
    if (value->generation != generation) {
      break;
    }
    dispatch(member, [this, value, generation, commandName,
                      label = assetLabel(member)](vehicle::CommandResult result) {
      if (value->generation != generation) {
        return;
      }
      if (!result.accepted) {
        fail(value, QString("%1 was rejected by %2: %3")
                        .arg(commandName, label, QString::fromStdString(result.message)));
        return;
      }
      --value->batchPending;
      if (value->batchPending == 0) {
        value->directCommandPending = false;
        value->state = value->holdIntendedState;
        value->statusMessage = QString("%1 accepted by every swarm member.").arg(commandName);
        value->lastError.clear();
        notify(value);
      }
    });
  }
  return true;
}

bool SwarmController::returnToLaunch(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (value->rollbackGeneration != 0 && value->rollbackGeneration == value->generation) {
    if (error != nullptr) {
      *error = "Preparation rollback is still landing or disarming swarm members.";
    }
    return false;
  }
  if (value->directCommandPending) {
    if (error != nullptr) {
      *error = "Another swarm command is still in progress.";
    }
    return false;
  }

  std::vector<SwarmAssetHandle> members;
  members.reserve(value->definition.memberAssetIds.size());
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(qString(assetId));
    QString telemetryError;
    const auto telemetry =
        asset.has_value() ? freshTelemetry(*asset, &telemetryError) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value()) {
      const QString failure = telemetryError.isEmpty()
                                  ? QString("Asset %1 is unavailable.").arg(qString(assetId))
                                  : telemetryError;
      if (error != nullptr) {
        *error = failure;
      }
      fail(value, failure);
      return false;
    }
    members.push_back(*asset);
  }

  ++value->generation;
  const std::uint64_t generation = value->generation;
  value->state = domain::swarm::SwarmRunState::Returning;
  value->statusMessage = "RTL commands accepted; monitoring return progress.";
  value->lastError.clear();
  value->batchPending = static_cast<int>(members.size());
  value->batchStartedAt = std::chrono::steady_clock::now();
  value->returningStartedAt = value->batchStartedAt;
  value->returningLastProgressAt = value->batchStartedAt;
  value->returningBestProgressMetric = std::numeric_limits<double>::infinity();
  value->motionSamples.clear();
  notify(value);

  for (const auto& member : members) {
    if (value->generation != generation ||
        value->state != domain::swarm::SwarmRunState::Returning) {
      break;
    }
    member.api->setReturnModeAsync(
        this, [this, value, generation, label = assetLabel(member)](vehicle::CommandResult result) {
          if (value->generation != generation ||
              value->state != domain::swarm::SwarmRunState::Returning) {
            return;
          }
          if (!result.accepted) {
            fail(value, QString("Return mode was rejected by %1: %2")
                            .arg(label, QString::fromStdString(result.message)));
            return;
          }
          --value->batchPending;
          if (value->batchPending == 0) {
            tickReturning(value);
          }
        });
  }
  return true;
}

void SwarmController::tickReturning(const std::shared_ptr<Runtime>& value) {
  const auto now = std::chrono::steady_clock::now();
  if (value->batchPending > 0) {
    if (now - value->batchStartedAt > kCommandBatchTimeout) {
      fail(value, "The swarm RTL command batch timed out.");
    }
    return;
  }

  bool allMembersHome = true;
  bool hasCompleteProgressMetric = true;
  double progressMetric = 0.0;
  QStringList waitingReasons;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    QString telemetryError;
    const auto telemetry =
        asset.has_value() ? freshTelemetry(*asset, &telemetryError) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value()) {
      fail(value, telemetryError.isEmpty()
                      ? QString("Asset %1 became unavailable during swarm RTL.").arg(assetIdString)
                      : telemetryError);
      return;
    }
    if (!validHomePosition(*telemetry)) {
      allMembersHome = false;
      hasCompleteProgressMetric = false;
      waitingReasons.append(QString("%1 home position").arg(assetLabel(*asset)));
      continue;
    }

    const domain::navigation::GeoPoint position{*telemetry->latitudeDeg, *telemetry->longitudeDeg,
                                                0.0};
    const domain::navigation::GeoPoint home{*telemetry->homeLatitudeDeg,
                                            *telemetry->homeLongitudeDeg, 0.0};
    const double distanceToHome = domain::navigation::distanceMeters(position, home);
    progressMetric += distanceToHome;
    bool memberHome = distanceToHome <= value->definition.config.arrivalRadiusMeters;
    if (!memberHome) {
      allMembersHome = false;
    }
    if (value->definition.assetTypeId == "uav") {
      const auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
      if (!relativeAltitude.has_value()) {
        hasCompleteProgressMetric = false;
        waitingReasons.append(QString("%1 altitude").arg(assetLabel(*asset)));
        memberHome = false;
        allMembersHome = false;
      } else {
        progressMetric += std::max(0.0, *relativeAltitude);
      }
      if (relativeAltitude.has_value() && *relativeAltitude >= kAirborneAltitudeMeters) {
        memberHome = false;
        allMembersHome = false;
      }
    }
    if (!memberHome && now - value->returningStartedAt > kReturnModeGracePeriod) {
      if (!telemetry->flightMode.has_value()) {
        waitingReasons.append(QString("%1 flight mode").arg(assetLabel(*asset)));
      } else if (!isReturnOrLandingMode(*telemetry->flightMode)) {
        fail(value, QString("%1 left RTL mode (%2).")
                        .arg(assetLabel(*asset), QString::fromStdString(*telemetry->flightMode)));
        return;
      }
    }
  }

  if (allMembersHome) {
    ++value->generation;
    value->state = domain::swarm::SwarmRunState::Completed;
    value->statusMessage = "Every member reached its configured home.";
    value->lastError.clear();
    value->batchPending = 0;
    notify(value);
    return;
  }

  if (hasCompleteProgressMetric && progressMetric + 0.5 < value->returningBestProgressMetric) {
    value->returningBestProgressMetric = progressMetric;
    value->returningLastProgressAt = now;
  }
  if (now - value->returningLastProgressAt > kReturnNoProgressTimeout) {
    fail(value, waitingReasons.isEmpty()
                    ? "Swarm RTL made no measurable progress for 30 seconds."
                    : QString("Swarm RTL made no progress while waiting for %1.")
                          .arg(waitingReasons.join(", ")));
    return;
  }

  const QString nextStatus =
      waitingReasons.isEmpty()
          ? QString("RTL in progress; aggregate distance/altitude remaining: %1 m.")
                .arg(progressMetric, 0, 'f', 1)
          : QString("RTL in progress; waiting for %1.").arg(waitingReasons.join(", "));
  if (value->statusMessage != nextStatus) {
    value->statusMessage = nextStatus;
    notify(value);
  }
}

void SwarmController::fail(const std::shared_ptr<Runtime>& value, const QString& reason) {
  if (value->state == domain::swarm::SwarmRunState::Preparing) {
    beginPreparationRollback(value, reason);
    return;
  }
  hold(value, domain::swarm::SwarmRunState::Faulted, reason);
}

void SwarmController::hold(const std::shared_ptr<Runtime>& value,
                           domain::swarm::SwarmRunState finalState, const QString& reason) {
  ++value->generation;
  value->state = domain::swarm::SwarmRunState::Holding;
  value->statusMessage = finalState == domain::swarm::SwarmRunState::Faulted ? QString() : reason;
  value->lastError = finalState == domain::swarm::SwarmRunState::Faulted ? reason : QString();
  value->holdIntendedState = finalState;
  value->batchPending = 0;
  value->directCommandPending = false;
  value->rollbackGeneration = 0;
  value->rollbackAwaitingLanding.clear();
  value->rollbackAwaitingDisarm.clear();
  notify(value);

  struct HoldCommand {
    SwarmAssetHandle asset;
    std::optional<domain::navigation::GeoPoint> altitudeHoldTarget;
  };
  const std::uint64_t generation = value->generation;
  std::vector<HoldCommand> commands;
  auto warning = std::make_shared<QString>();
  auto rejected = std::make_shared<bool>(false);
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
      *warning = QString("Unable to hold disconnected member %1.").arg(assetIdString);
      continue;
    }
    std::optional<domain::navigation::GeoPoint> altitudeHoldTarget;
    if (value->definition.assetTypeId == "uav") {
      const auto telemetry = asset->api->latestTelemetry();
      if (telemetry.has_value() && validPosition(*telemetry)) {
        auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
        if (value->definition.commonRelativeAltitudeMeters.has_value()) {
          relativeAltitude = value->definition.commonRelativeAltitudeMeters;
        }
        if (relativeAltitude.has_value() && std::isfinite(*relativeAltitude)) {
          altitudeHoldTarget = domain::navigation::GeoPoint{
              *telemetry->latitudeDeg, *telemetry->longitudeDeg, *relativeAltitude};
        }
      }
      if (!altitudeHoldTarget.has_value()) {
        *warning = QString("Unable to calculate an altitude-hold target for %1; using autopilot "
                           "Hold as a fallback.")
                       .arg(assetLabel(*asset));
      }
    }
    commands.push_back({*asset, altitudeHoldTarget});
  }
  auto pending = std::make_shared<int>(static_cast<int>(commands.size()));
  for (const auto& command : commands) {
    const auto callback = [this, value, generation, pending, warning, rejected, finalState,
                           label = assetLabel(command.asset)](vehicle::CommandResult result) {
      if (value->generation != generation) {
        return;
      }
      if (!result.accepted) {
        *rejected = true;
        *warning = QString("Hold was rejected by %1: %2")
                       .arg(label, QString::fromStdString(result.message));
      }
      --*pending;
      if (*pending == 0) {
        value->state = *rejected ? domain::swarm::SwarmRunState::Faulted : finalState;
        if (!warning->isEmpty()) {
          value->lastError =
              value->lastError.isEmpty() ? *warning : value->lastError + " " + *warning;
        }
        notify(value);
      }
    };
    if (command.altitudeHoldTarget.has_value()) {
      command.asset.api->gotoLocationAsync(*command.altitudeHoldTarget, this, callback);
    } else {
      command.asset.api->setHoldModeAsync(this, callback);
    }
  }
  if (commands.empty()) {
    value->state = finalState;
    if (!warning->isEmpty()) {
      value->lastError = value->lastError.isEmpty() ? *warning : value->lastError + " " + *warning;
    }
    notify(value);
  }
}

void SwarmController::beginPreparationRollback(const std::shared_ptr<Runtime>& value,
                                               const QString& reason,
                                               domain::swarm::SwarmRunState finalState) {
  ++value->generation;
  value->state = domain::swarm::SwarmRunState::Holding;
  value->statusMessage = "Preparation failed; rolling back automatic arm and takeoff actions.";
  value->lastError = reason;
  value->directCommandPending = false;
  value->rollbackFinalState = finalState;
  value->rollbackAwaitingLanding = value->newlyTakenOff;
  value->rollbackAwaitingDisarm = value->newlyArmed;
  value->rollbackDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  value->rollbackGeneration = value->generation;
  notify(value);

  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(qString(assetId));
    if (asset.has_value() && asset->api != nullptr && asset->api->isConnected()) {
      asset->api->setHoldModeAsync(this, [](vehicle::CommandResult) {});
    }
  }
  for (const auto& assetId : value->newlyTakenOff) {
    const auto asset = assetLookup_(assetId);
    if (asset.has_value() && asset->api != nullptr && asset->api->isConnected()) {
      asset->api->setLandModeAsync(this, [](vehicle::CommandResult) {});
    }
  }
  checkPreparationRollback(value, value->rollbackGeneration);
}

void SwarmController::checkPreparationRollback(const std::shared_ptr<Runtime>& value,
                                               std::uint64_t rollbackGeneration) {
  if (rollbackGeneration == 0 || value->generation != rollbackGeneration ||
      value->rollbackGeneration != rollbackGeneration) {
    return;
  }
  if (std::chrono::steady_clock::now() > value->rollbackDeadline) {
    value->state = domain::swarm::SwarmRunState::Faulted;
    value->lastError += " Rollback timed out; verify vehicle state manually.";
    notify(value);
    value->rollbackAwaitingLanding.clear();
    value->rollbackAwaitingDisarm.clear();
    value->rollbackGeneration = 0;
    return;
  }

  for (auto it = value->rollbackAwaitingLanding.begin();
       it != value->rollbackAwaitingLanding.end();) {
    const auto telemetry = freshTelemetry(*it);
    const auto relativeAltitude =
        telemetry.has_value() ? vehicle::relativeAltitudeMeters(*telemetry) : std::nullopt;
    if (relativeAltitude.has_value() && *relativeAltitude < kAirborneAltitudeMeters) {
      it = value->rollbackAwaitingLanding.erase(it);
    } else {
      ++it;
    }
  }

  QSet<QString> readyToDisarm;
  for (const auto& assetId : value->rollbackAwaitingDisarm) {
    const auto telemetry = freshTelemetry(assetId);
    const auto relativeAltitude =
        telemetry.has_value() ? vehicle::relativeAltitudeMeters(*telemetry) : std::nullopt;
    const bool safelyStopped =
        telemetry.has_value() &&
        (value->definition.assetTypeId != "uav" ||
         (relativeAltitude.has_value() && *relativeAltitude < kAirborneAltitudeMeters));
    if (!value->rollbackAwaitingLanding.contains(assetId) && safelyStopped) {
      readyToDisarm.insert(assetId);
    }
  }
  for (const auto& assetId : readyToDisarm) {
    value->rollbackAwaitingDisarm.remove(assetId);
    const auto asset = assetLookup_(assetId);
    if (asset.has_value() && asset->api != nullptr && asset->api->isConnected()) {
      asset->api->disarmAsync(false, this, [](vehicle::CommandResult) {});
    }
  }
  if (value->rollbackAwaitingLanding.isEmpty() && value->rollbackAwaitingDisarm.isEmpty()) {
    finishPreparationRollback(value, rollbackGeneration);
  }
}

void SwarmController::finishPreparationRollback(const std::shared_ptr<Runtime>& value,
                                                std::uint64_t rollbackGeneration) {
  if (value->generation != rollbackGeneration || value->rollbackGeneration != rollbackGeneration) {
    return;
  }
  value->rollbackGeneration = 0;
  value->state = value->rollbackFinalState;
  notify(value);
}

void SwarmController::stop(const QString& groupId, const QString& reason) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    return;
  }
  if (value->state == domain::swarm::SwarmRunState::Preparing) {
    beginPreparationRollback(value, reason.isEmpty() ? "Preparation stopped by operator." : reason,
                             domain::swarm::SwarmRunState::Ready);
    return;
  }
  if (value->state == domain::swarm::SwarmRunState::Holding &&
      value->rollbackGeneration == value->generation) {
    return;
  }
  if (value->state == domain::swarm::SwarmRunState::Holding) {
    return;
  }
  const auto finalState = domain::swarm::isActiveSwarmState(value->state)
                              ? domain::swarm::SwarmRunState::Ready
                              : value->state;
  hold(value, finalState, reason);
}

void SwarmController::retryHold(const QString& groupId) {
  const auto value = runtime(groupId);
  if (value == nullptr || value->rollbackGeneration == value->generation) {
    return;
  }
  hold(value, value->holdIntendedState, value->lastError);
}

void SwarmController::removeAsset(const QString& assetId) {
  const auto groupId = activeGroupForAsset(assetId);
  const auto value = runtime(groupId);
  if (value == nullptr) {
    return;
  }
  if (domain::swarm::isActiveSwarmState(value->state)) {
    stop(groupId, "A swarm member was removed.");
  }
  const std::string memberId = stdString(assetId);
  value->definition.memberAssetIds.erase(std::remove(value->definition.memberAssetIds.begin(),
                                                     value->definition.memberAssetIds.end(),
                                                     memberId),
                                         value->definition.memberAssetIds.end());
  if (value->definition.memberAssetIds.size() < 3) {
    runtimes_.remove(groupId);
    emit groupsChanged();
    updateTimerActivity();
    return;
  }
  notify(value);
}

void SwarmController::stopAll() {
  for (const auto& value : runtimes_) {
    if (domain::swarm::isActiveSwarmState(value->state)) {
      stop(qString(value->definition.id), "Application shutdown.");
    }
  }
}

void SwarmController::onTick() {
  for (const auto& value : runtimes_) {
    if (value->state == domain::swarm::SwarmRunState::Preparing) {
      checkPreparation(value);
    } else if (value->state == domain::swarm::SwarmRunState::Running) {
      tickRunning(value);
    } else if (value->state == domain::swarm::SwarmRunState::Returning) {
      tickReturning(value);
    } else if (value->state == domain::swarm::SwarmRunState::Holding &&
               (!value->rollbackAwaitingLanding.isEmpty() ||
                !value->rollbackAwaitingDisarm.isEmpty())) {
      checkPreparationRollback(value, value->rollbackGeneration);
    } else if (value->state == domain::swarm::SwarmRunState::Holding &&
               value->directCommandPending &&
               std::chrono::steady_clock::now() - value->batchStartedAt > kCommandBatchTimeout) {
      fail(value, "The swarm command batch timed out.");
    }
  }
  updateTimerActivity();
}

void SwarmController::notify(const std::shared_ptr<Runtime>& value) {
  updateTimerActivity();
  emit groupChanged(qString(value->definition.id));
}

void SwarmController::updateTimerActivity() {
  const bool needsTimer = std::any_of(runtimes_.cbegin(), runtimes_.cend(), [](const auto& value) {
    return (domain::swarm::isActiveSwarmState(value->state) &&
            value->state != domain::swarm::SwarmRunState::Holding) ||
           (value->state == domain::swarm::SwarmRunState::Holding &&
            (value->rollbackGeneration == value->generation || value->directCommandPending));
  });
  if (needsTimer && !timer_->isActive()) {
    timer_->start();
  } else if (!needsTimer && timer_->isActive()) {
    timer_->stop();
  }
}

} // namespace e2c::application::swarm
