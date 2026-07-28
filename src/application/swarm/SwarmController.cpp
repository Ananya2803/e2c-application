#include "application/swarm/SwarmController.h"

#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <limits>
#include <memory>

namespace e2c::application::swarm {

namespace {

constexpr auto kTelemetryMaximumAge = std::chrono::seconds(2);
constexpr auto kCommandBatchTimeout = std::chrono::seconds(3);
constexpr auto kPreparationTimeout = std::chrono::seconds(60);
constexpr double kAltitudeToleranceMeters = 2.0;
constexpr int kRequiredStableAltitudeSamples = 3;
constexpr double kAirborneAltitudeMeters = 1.0;
constexpr double kMinimumUavRelativeAltitudeMeters = 10.0;
constexpr double kTickSeconds = 0.5;

bool validPosition(const vehicle::TelemetrySnapshot& telemetry) {
  return telemetry.latitudeDeg.has_value() && telemetry.longitudeDeg.has_value() &&
         std::isfinite(*telemetry.latitudeDeg) && std::isfinite(*telemetry.longitudeDeg) &&
         *telemetry.latitudeDeg >= -90.0 && *telemetry.latitudeDeg <= 90.0 &&
         *telemetry.longitudeDeg >= -180.0 && *telemetry.longitudeDeg <= 180.0;
}

QString assetLabel(const SwarmAssetHandle& asset) {
  return asset.callsign.trimmed().isEmpty() ? asset.id : asset.callsign;
}

} // namespace

struct SwarmController::Runtime {
  domain::swarm::SwarmDefinition definition;
  domain::swarm::SwarmRunState state = domain::swarm::SwarmRunState::Ready;
  QString lastError;
  std::uint64_t generation = 0;
  std::chrono::steady_clock::time_point preparationDeadline;
  std::chrono::steady_clock::time_point batchStartedAt;
  bool batchOutstanding = false;
  int batchPending = 0;
  bool altitudeCommandsAccepted = false;
  QHash<QString, int> altitudeStableSamples;
  QSet<QString> newlyArmed;
  QSet<QString> newlyTakenOff;
  QSet<QString> rollbackAwaitingLanding;
  QSet<QString> rollbackAwaitingDisarm;
  domain::swarm::SwarmRunState rollbackFinalState = domain::swarm::SwarmRunState::Faulted;
  std::chrono::steady_clock::time_point rollbackDeadline;
  QHash<QString, domain::navigation::GeoPoint> previousPositions;
  QHash<QString, std::chrono::steady_clock::time_point> previousPositionTimes;
};

SwarmController::SwarmController(AssetLookup assetLookup, QObject* parent)
    : QObject(parent), assetLookup_(std::move(assetLookup)) {
  timer_ = new QTimer(this);
  timer_->setInterval(500);
  connect(timer_, &QTimer::timeout, this, &SwarmController::onTick);
  timer_->start();
}

bool SwarmController::isActiveState(domain::swarm::SwarmRunState state) {
  return state == domain::swarm::SwarmRunState::Preparing ||
         state == domain::swarm::SwarmRunState::Running ||
         state == domain::swarm::SwarmRunState::Holding;
}

QString SwarmController::stateName(domain::swarm::SwarmRunState state) {
  switch (state) {
  case domain::swarm::SwarmRunState::Ready:
    return "Ready";
  case domain::swarm::SwarmRunState::Preparing:
    return "Preparing";
  case domain::swarm::SwarmRunState::Running:
    return "Running";
  case domain::swarm::SwarmRunState::Holding:
    return "Holding";
  case domain::swarm::SwarmRunState::Completed:
    return "Completed";
  case domain::swarm::SwarmRunState::Faulted:
    return "Faulted";
  }
  return "Unknown";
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
  if (definition.name.trimmed().isEmpty()) {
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
    if (memberId.isEmpty() || uniqueIds.contains(memberId)) {
      return reject("Swarm members must be unique.");
    }
    uniqueIds.insert(memberId);
    const auto asset = assetLookup_(memberId);
    if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
      return reject(QString("Asset %1 does not have a live command link.").arg(memberId));
    }
    if (asset->assetTypeId != definition.assetTypeId) {
      return reject("All swarm members must have the same asset type.");
    }
    if (!activeGroupForAsset(memberId).isEmpty()) {
      return reject(QString("%1 already belongs to another swarm group.").arg(assetLabel(*asset)));
    }
  }

  for (const auto& existing : runtimes_) {
    if (existing->definition.name.compare(definition.name, Qt::CaseInsensitive) == 0) {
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
  if (value.id.isEmpty()) {
    value.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
  }
  if (runtimes_.contains(value.id)) {
    if (error != nullptr) {
      *error = "A swarm group with this identifier already exists.";
    }
    return false;
  }
  auto valueRuntime = std::make_shared<Runtime>();
  valueRuntime->definition = std::move(value);
  runtimes_.insert(valueRuntime->definition.id, valueRuntime);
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
  if (isActiveState(value->state)) {
    if (error != nullptr) {
      *error = "Stop the swarm group before deleting it.";
    }
    return false;
  }
  runtimes_.remove(groupId);
  emit groupsChanged();
  return true;
}

bool SwarmController::updateConfiguration(const QString& groupId, double separationMeters,
                                          double maximumSpeedMetersPerSecond, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || isActiveState(value->state)) {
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
                                     std::optional<double> commonAltitudeMslMeters,
                                     QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || isActiveState(value->state)) {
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
  if (value->definition.assetTypeId == "uav" &&
      (!commonAltitudeMslMeters.has_value() || !std::isfinite(*commonAltitudeMslMeters))) {
    if (error != nullptr) {
      *error = "Enter a common MSL altitude for the UAV swarm.";
    }
    return false;
  }

  value->definition.destination = destination;
  value->definition.commonAltitudeMslMeters = commonAltitudeMslMeters;
  value->state = domain::swarm::SwarmRunState::Ready;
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
  std::sort(values.begin(), values.end(), [](const auto& lhs, const auto& rhs) {
    return lhs.name.compare(rhs.name, Qt::CaseInsensitive) < 0;
  });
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

QString SwarmController::activeGroupForAsset(const QString& assetId) const {
  for (const auto& value : runtimes_) {
    if (std::find(value->definition.memberAssetIds.begin(), value->definition.memberAssetIds.end(),
                  assetId) != value->definition.memberAssetIds.end()) {
      return value->definition.id;
    }
  }
  return {};
}

bool SwarmController::isAssetControlled(const QString& assetId) const {
  const auto groupId = activeGroupForAsset(assetId);
  const auto value = runtime(groupId);
  return value != nullptr && isActiveState(value->state);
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
  const auto telemetry = asset->api->latestTelemetry();
  if (!telemetry.has_value() || !telemetry->receivedAt.has_value() ||
      std::chrono::steady_clock::now() - *telemetry->receivedAt > kTelemetryMaximumAge) {
    if (error != nullptr) {
      *error = QString("Telemetry for %1 is unavailable or stale.").arg(assetLabel(*asset));
    }
    return std::nullopt;
  }
  if (!validPosition(*telemetry)) {
    if (error != nullptr) {
      *error = QString("Telemetry for %1 has no valid position.").arg(assetLabel(*asset));
    }
    return std::nullopt;
  }
  if (telemetry->gpsFixType.has_value() && *telemetry->gpsFixType < 3) {
    if (error != nullptr) {
      *error = QString("%1 does not have a 3D GPS fix.").arg(assetLabel(*asset));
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
    QString telemetryError;
    const auto telemetry = freshTelemetry(assetId, &telemetryError);
    if (!telemetry.has_value()) {
      if (error != nullptr) {
        *error = telemetryError;
      }
      return false;
    }
    if (value.definition.assetTypeId == "uav") {
      if (!value.definition.commonAltitudeMslMeters.has_value() ||
          !telemetry->homeAltitudeMeters.has_value() ||
          !std::isfinite(*telemetry->homeAltitudeMeters)) {
        if (error != nullptr) {
          *error = "Every UAV requires a valid home MSL altitude.";
        }
        return false;
      }
      if (*value.definition.commonAltitudeMslMeters - *telemetry->homeAltitudeMeters <
          kMinimumUavRelativeAltitudeMeters) {
        if (error != nullptr) {
          *error = "The common MSL altitude must be at least 10 m above every member's home.";
        }
        return false;
      }
    }
  }
  return true;
}

bool SwarmController::start(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr || isActiveState(value->state)) {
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
  value->lastError.clear();
  value->newlyArmed.clear();
  value->newlyTakenOff.clear();
  value->altitudeStableSamples.clear();
  value->altitudeCommandsAccepted = false;
  value->preparationDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  notify(value);
  beginArmStage(value);
  return true;
}

void SwarmController::beginArmStage(const std::shared_ptr<Runtime>& value) {
  const std::uint64_t generation = value->generation;
  std::vector<SwarmAssetHandle> assetsToArm;
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(assetId);
    const auto telemetry =
        asset.has_value() && asset->api != nullptr ? asset->api->latestTelemetry() : std::nullopt;
    if (asset.has_value() && asset->api != nullptr &&
        !(telemetry.has_value() && telemetry->armed.value_or(false))) {
      value->newlyArmed.insert(assetId);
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
    const auto asset = assetLookup_(assetId);
    const auto telemetry =
        asset.has_value() && asset->api != nullptr ? asset->api->latestTelemetry() : std::nullopt;
    if (!asset.has_value() || asset->api == nullptr || !telemetry.has_value() ||
        !telemetry->homeAltitudeMeters.has_value()) {
      beginPreparationRollback(value, "UAV telemetry became unavailable during preparation.");
      return;
    }
    const double relativeTarget =
        *value->definition.commonAltitudeMslMeters - *telemetry->homeAltitudeMeters;
    const bool wasAirborne =
        telemetry->relativeAltitudeMeters.value_or(0.0) >= kAirborneAltitudeMeters;
    commands.push_back({*asset, *telemetry, relativeTarget, wasAirborne});
  }

  const std::uint64_t generation = value->generation;
  auto pending = std::make_shared<int>(static_cast<int>(commands.size()));
  auto failed = std::make_shared<bool>(false);
  for (const auto& command : commands) {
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
    QString error;
    const auto telemetry = freshTelemetry(assetId, &error);
    if (!telemetry.has_value() || !telemetry->absoluteAltitudeMeters.has_value()) {
      beginPreparationRollback(value,
                               error.isEmpty() ? "UAV altitude telemetry is unavailable." : error);
      return;
    }
    if (std::abs(*telemetry->absoluteAltitudeMeters - *value->definition.commonAltitudeMslMeters) <=
        kAltitudeToleranceMeters) {
      value->altitudeStableSamples[assetId] += 1;
    } else {
      value->altitudeStableSamples[assetId] = 0;
    }
    allStable =
        allStable && value->altitudeStableSamples.value(assetId) >= kRequiredStableAltitudeSamples;
  }
  if (allStable) {
    beginRunning(value);
  }
}

void SwarmController::beginRunning(const std::shared_ptr<Runtime>& value) {
  value->state = domain::swarm::SwarmRunState::Running;
  value->batchOutstanding = false;
  value->previousPositions.clear();
  value->previousPositionTimes.clear();
  notify(value);
  tickRunning(value);
}

void SwarmController::tickRunning(const std::shared_ptr<Runtime>& value) {
  const auto now = std::chrono::steady_clock::now();
  if (value->batchOutstanding) {
    if (now - value->batchStartedAt > kCommandBatchTimeout) {
      fail(value, "A rolling goto command batch timed out.");
    }
    return;
  }

  std::vector<domain::swarm::BoidState> states;
  states.reserve(value->definition.memberAssetIds.size());
  for (const auto& assetId : value->definition.memberAssetIds) {
    QString error;
    const auto telemetry = freshTelemetry(assetId, &error);
    if (!telemetry.has_value()) {
      fail(value, error);
      return;
    }

    domain::swarm::Vector2 velocity;
    if (telemetry->xVelocityMetersPerSecond.has_value() &&
        telemetry->yVelocityMetersPerSecond.has_value() &&
        std::isfinite(*telemetry->xVelocityMetersPerSecond) &&
        std::isfinite(*telemetry->yVelocityMetersPerSecond)) {
      velocity.north = *telemetry->xVelocityMetersPerSecond;
      velocity.east = *telemetry->yVelocityMetersPerSecond;
    } else if (value->previousPositions.contains(assetId) &&
               value->previousPositionTimes.contains(assetId)) {
      const double elapsed =
          std::chrono::duration<double>(now - value->previousPositionTimes.value(assetId)).count();
      if (elapsed > 0.0) {
        const auto offset = domain::swarm::projectToLocalMeters(
            {*telemetry->latitudeDeg, *telemetry->longitudeDeg, 0.0},
            value->previousPositions.value(assetId));
        velocity = {offset.east / elapsed, offset.north / elapsed};
      }
    }

    const double targetAltitude =
        value->definition.assetTypeId == "uav"
            ? *value->definition.commonAltitudeMslMeters - *telemetry->homeAltitudeMeters
            : 0.0;
    states.push_back({assetId.toStdString(),
                      {*telemetry->latitudeDeg, *telemetry->longitudeDeg, targetAltitude},
                      velocity});
    value->previousPositions[assetId] = {*telemetry->latitudeDeg, *telemetry->longitudeDeg,
                                         targetAltitude};
    value->previousPositionTimes[assetId] = now;
  }

  if (domain::swarm::swarmCentroidDistanceMeters(states, *value->definition.destination) <=
      value->definition.config.arrivalRadiusMeters) {
    hold(value, domain::swarm::SwarmRunState::Completed, "Destination reached.");
    return;
  }

  const auto targets = domain::swarm::computeBoidTargets(states, *value->definition.destination,
                                                         value->definition.config, kTickSeconds);
  if (targets.size() != states.size()) {
    fail(value, "The boids solver could not produce a complete target batch.");
    return;
  }

  const std::uint64_t generation = value->generation;
  value->batchOutstanding = true;
  value->batchPending = static_cast<int>(targets.size());
  value->batchStartedAt = now;
  for (const auto& target : targets) {
    const QString assetId = QString::fromStdString(target.id);
    const auto asset = assetLookup_(assetId);
    if (!asset.has_value() || asset->api == nullptr) {
      fail(value, QString("Asset %1 disconnected while dispatching targets.").arg(assetId));
      return;
    }
    asset->api->gotoLocationAsync(
        target.location, this,
        [this, value, generation, label = assetLabel(*asset)](vehicle::CommandResult result) {
          if (value->generation != generation ||
              value->state != domain::swarm::SwarmRunState::Running) {
            return;
          }
          if (!result.accepted) {
            fail(value, QString("Rolling goto was rejected by %1: %2")
                            .arg(label, QString::fromStdString(result.message)));
            return;
          }
          --value->batchPending;
          if (value->batchPending == 0) {
            value->batchOutstanding = false;
          }
        });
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
  value->lastError = finalState == domain::swarm::SwarmRunState::Faulted ? reason : QString();
  value->batchOutstanding = false;
  notify(value);

  const std::uint64_t generation = value->generation;
  std::vector<SwarmAssetHandle> connectedAssets;
  auto holdFailed = std::make_shared<QString>();
  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(assetId);
    if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
      *holdFailed = QString("Unable to hold disconnected member %1.").arg(assetId);
      continue;
    }
    connectedAssets.push_back(*asset);
  }
  auto pending = std::make_shared<int>(static_cast<int>(connectedAssets.size()));
  for (const auto& asset : connectedAssets) {
    asset.api->setHoldModeAsync(this, [this, value, generation, pending, holdFailed, finalState,
                                       label = assetLabel(asset)](vehicle::CommandResult result) {
      if (value->generation != generation) {
        return;
      }
      if (!result.accepted) {
        *holdFailed = QString("Hold was rejected by %1: %2")
                          .arg(label, QString::fromStdString(result.message));
      }
      --*pending;
      if (*pending == 0) {
        if (!holdFailed->isEmpty()) {
          value->state = domain::swarm::SwarmRunState::Faulted;
          value->lastError = *holdFailed;
        } else {
          value->state = finalState;
        }
        notify(value);
      }
    });
  }
  if (*pending == 0) {
    value->state = holdFailed->isEmpty() ? finalState : domain::swarm::SwarmRunState::Faulted;
    if (!holdFailed->isEmpty()) {
      value->lastError = *holdFailed;
    }
    notify(value);
  }
}

void SwarmController::beginPreparationRollback(const std::shared_ptr<Runtime>& value,
                                               const QString& reason,
                                               domain::swarm::SwarmRunState finalState) {
  ++value->generation;
  value->state = domain::swarm::SwarmRunState::Holding;
  value->lastError = reason;
  value->rollbackFinalState = finalState;
  value->rollbackAwaitingLanding = value->newlyTakenOff;
  value->rollbackAwaitingDisarm = value->newlyArmed;
  value->rollbackDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  notify(value);

  for (const auto& assetId : value->definition.memberAssetIds) {
    const auto asset = assetLookup_(assetId);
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
  checkPreparationRollback(value);
}

void SwarmController::checkPreparationRollback(const std::shared_ptr<Runtime>& value) {
  if (std::chrono::steady_clock::now() > value->rollbackDeadline) {
    value->state = domain::swarm::SwarmRunState::Faulted;
    value->lastError += " Rollback timed out; verify vehicle state manually.";
    notify(value);
    value->rollbackAwaitingLanding.clear();
    value->rollbackAwaitingDisarm.clear();
    return;
  }

  for (auto it = value->rollbackAwaitingLanding.begin();
       it != value->rollbackAwaitingLanding.end();) {
    const auto telemetry = freshTelemetry(*it);
    if (telemetry.has_value() &&
        telemetry->relativeAltitudeMeters.value_or(std::numeric_limits<double>::infinity()) <
            kAirborneAltitudeMeters) {
      it = value->rollbackAwaitingLanding.erase(it);
    } else {
      ++it;
    }
  }

  QSet<QString> readyToDisarm;
  for (const auto& assetId : value->rollbackAwaitingDisarm) {
    const auto telemetry = freshTelemetry(assetId);
    const bool safelyStopped =
        telemetry.has_value() &&
        (value->definition.assetTypeId != "uav" ||
         telemetry->relativeAltitudeMeters.value_or(std::numeric_limits<double>::infinity()) <
             kAirborneAltitudeMeters);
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
    finishPreparationRollback(value);
  }
}

void SwarmController::finishPreparationRollback(const std::shared_ptr<Runtime>& value) {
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
  if (!isActiveState(value->state)) {
    return;
  }
  hold(value, domain::swarm::SwarmRunState::Ready, reason);
}

void SwarmController::retryHold(const QString& groupId) {
  const auto value = runtime(groupId);
  if (value != nullptr) {
    hold(value, domain::swarm::SwarmRunState::Faulted, value->lastError);
  }
}

void SwarmController::removeAsset(const QString& assetId) {
  const auto groupId = activeGroupForAsset(assetId);
  const auto value = runtime(groupId);
  if (value == nullptr) {
    return;
  }
  if (isActiveState(value->state)) {
    stop(groupId, "A swarm member was removed.");
  }
  value->definition.memberAssetIds.erase(std::remove(value->definition.memberAssetIds.begin(),
                                                     value->definition.memberAssetIds.end(),
                                                     assetId),
                                         value->definition.memberAssetIds.end());
  if (value->definition.memberAssetIds.size() < 3) {
    runtimes_.remove(groupId);
    emit groupsChanged();
    return;
  }
  notify(value);
}

void SwarmController::stopAll() {
  for (const auto& value : runtimes_) {
    if (isActiveState(value->state)) {
      stop(value->definition.id, "Application shutdown.");
    }
  }
}

void SwarmController::onTick() {
  for (const auto& value : runtimes_) {
    if (value->state == domain::swarm::SwarmRunState::Preparing) {
      checkPreparation(value);
    } else if (value->state == domain::swarm::SwarmRunState::Running) {
      tickRunning(value);
    } else if (value->state == domain::swarm::SwarmRunState::Holding &&
               (!value->rollbackAwaitingLanding.isEmpty() ||
                !value->rollbackAwaitingDisarm.isEmpty())) {
      checkPreparationRollback(value);
    }
  }
}

void SwarmController::notify(const std::shared_ptr<Runtime>& value) {
  emit groupChanged(value->definition.id);
}

} // namespace e2c::application::swarm
//
