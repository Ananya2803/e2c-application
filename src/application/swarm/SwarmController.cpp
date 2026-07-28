#include "application/swarm/SwarmController.h"
#include "application/vehicle/TelemetryNavigation.h"
#include "domain/navigation/GeoMath.h"

#include <QTimer>
#include <QUuid>

#include <algorithm>
#include <cmath>
#include <memory>

namespace e2c::application::swarm {

namespace {

constexpr auto kTelemetryMaximumAge = std::chrono::seconds(2);
constexpr auto kCommandBatchTimeout = std::chrono::seconds(3);
constexpr auto kPreparationTimeout = std::chrono::seconds(60);
constexpr double kAltitudeToleranceMeters = 2.0;
constexpr int kRequiredStableAltitudeSamples = 3;
constexpr double kAirborneAltitudeMeters = 1.0;
constexpr double kTickSeconds = 0.5;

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
  QString lastError;
  std::uint64_t generation = 0;
  std::chrono::steady_clock::time_point preparationDeadline;
  std::chrono::steady_clock::time_point batchStartedAt;
  int batchPending = 0;
  bool altitudeCommandsAccepted = false;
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
                                     std::optional<double> commonAltitudeMslMeters,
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
  const auto groupId = activeGroupForAsset(assetId);
  const auto value = runtime(groupId);
  return value != nullptr && domain::swarm::isActiveSwarmState(value->state);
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
      const auto homeAltitude = vehicle::homeMslAltitudeMeters(*telemetry);
      if (!value.definition.commonAltitudeMslMeters.has_value() || !homeAltitude.has_value()) {
        if (error != nullptr) {
          *error = "Every UAV requires a valid home MSL altitude.";
        }
        return false;
      }
      if (*value.definition.commonAltitudeMslMeters - *homeAltitude <
          domain::swarm::kMinimumUavRelativeAltitudeMeters) {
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
  value->lastError.clear();
  value->newlyArmed.clear();
  value->newlyTakenOff.clear();
  value->altitudeStableSamples.clear();
  value->lastAltitudeSamples.clear();
  value->altitudeCommandsAccepted = false;
  value->preparationDeadline = std::chrono::steady_clock::now() + kPreparationTimeout;
  notify(value);
  beginArmStage(value);
  return true;
}

bool SwarmController::configureAndStart(const QString& groupId, double separationMeters,
                                        double maximumSpeedMetersPerSecond,
                                        const domain::navigation::GeoPoint& destination,
                                        std::optional<double> commonAltitudeMslMeters,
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
      !setDestination(groupId, destination, commonAltitudeMslMeters, error) ||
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
    const auto relativeTarget =
        telemetry.has_value() && value->definition.commonAltitudeMslMeters.has_value()
            ? vehicle::relativeAltitudeForMsl(*telemetry,
                                              *value->definition.commonAltitudeMslMeters)
            : std::nullopt;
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
        telemetry.has_value() ? vehicle::mslAltitudeMeters(*telemetry) : std::nullopt;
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
      if (std::abs(*altitude - *value->definition.commonAltitudeMslMeters) <=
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
    beginRunning(value);
  }
}

void SwarmController::beginRunning(const std::shared_ptr<Runtime>& value) {
  value->state = domain::swarm::SwarmRunState::Running;
  value->batchPending = 0;
  value->motionSamples.clear();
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
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    QString error;
    const auto telemetry = asset.has_value() ? freshTelemetry(*asset, &error) : std::nullopt;
    if (!asset.has_value() || !telemetry.has_value()) {
      fail(value, error.isEmpty() ? QString("Asset %1 disconnected.").arg(assetIdString) : error);
      return;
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
      const auto relativeTarget = value->definition.commonAltitudeMslMeters.has_value()
                                      ? vehicle::relativeAltitudeForMsl(
                                            *telemetry, *value->definition.commonAltitudeMslMeters)
                                      : std::nullopt;
      if (!relativeTarget.has_value()) {
        fail(value, QString("Home altitude for %1 became unavailable.").arg(assetLabel(*asset)));
        return;
      }
      targetAltitude = *relativeTarget;
    }
    states.push_back(
        {assetId, {*telemetry->latitudeDeg, *telemetry->longitudeDeg, targetAltitude}, velocity});
    members.push_back({*asset});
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
  value->batchPending = static_cast<int>(targets.size());
  value->batchStartedAt = now;
  for (std::size_t index = 0; index < targets.size(); ++index) {
    if (value->generation != generation || value->state != domain::swarm::SwarmRunState::Running) {
      break;
    }
    const auto& target = targets[index];
    const auto& member = members[index];
    member.asset.api->gotoLocationAsync(
        target.location, this,
        [this, value, generation, label = assetLabel(member.asset)](vehicle::CommandResult result) {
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
        });
  }
}

bool SwarmController::returnToLaunch(const QString& groupId, QString* error) {
  const auto value = runtime(groupId);
  if (value == nullptr) {
    if (error != nullptr) {
      *error = "The swarm group no longer exists.";
    }
    return false;
  }
  if (value->rollbackGeneration == value->generation) {
    if (error != nullptr) {
      *error = "Preparation rollback is still landing or disarming swarm members.";
    }
    return false;
  }
  if (value->state != domain::swarm::SwarmRunState::Running) {
    if (error != nullptr) {
      *error = "Swarm RTL is available only while the group is running.";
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
  value->lastError.clear();
  value->batchPending = static_cast<int>(members.size());
  value->batchStartedAt = std::chrono::steady_clock::now();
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
      continue;
    }

    const domain::navigation::GeoPoint position{*telemetry->latitudeDeg, *telemetry->longitudeDeg,
                                                0.0};
    const domain::navigation::GeoPoint home{*telemetry->homeLatitudeDeg,
                                            *telemetry->homeLongitudeDeg, 0.0};
    if (domain::navigation::distanceMeters(position, home) >
        value->definition.config.arrivalRadiusMeters) {
      allMembersHome = false;
    }
    if (value->definition.assetTypeId == "uav") {
      const auto relativeAltitude = vehicle::relativeAltitudeMeters(*telemetry);
      if (!relativeAltitude.has_value() || *relativeAltitude >= kAirborneAltitudeMeters) {
        allMembersHome = false;
      }
    }
  }

  if (allMembersHome) {
    ++value->generation;
    value->state = domain::swarm::SwarmRunState::Completed;
    value->lastError.clear();
    value->batchPending = 0;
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
  value->lastError = finalState == domain::swarm::SwarmRunState::Faulted ? reason : QString();
  value->holdIntendedState = finalState;
  value->batchPending = 0;
  value->rollbackGeneration = 0;
  value->rollbackAwaitingLanding.clear();
  value->rollbackAwaitingDisarm.clear();
  notify(value);

  const std::uint64_t generation = value->generation;
  std::vector<SwarmAssetHandle> connectedAssets;
  auto warning = std::make_shared<QString>();
  auto rejected = std::make_shared<bool>(false);
  for (const auto& assetId : value->definition.memberAssetIds) {
    const QString assetIdString = qString(assetId);
    const auto asset = assetLookup_(assetIdString);
    if (!asset.has_value() || asset->api == nullptr || !asset->api->isConnected()) {
      *warning = QString("Unable to hold disconnected member %1.").arg(assetIdString);
      continue;
    }
    connectedAssets.push_back(*asset);
  }
  auto pending = std::make_shared<int>(static_cast<int>(connectedAssets.size()));
  for (const auto& asset : connectedAssets) {
    asset.api->setHoldModeAsync(this, [this, value, generation, pending, warning, rejected,
                                       finalState,
                                       label = assetLabel(asset)](vehicle::CommandResult result) {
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
    });
  }
  if (connectedAssets.empty()) {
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
  value->lastError = reason;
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
  if (!domain::swarm::isActiveSwarmState(value->state)) {
    return;
  }
  hold(value, domain::swarm::SwarmRunState::Ready, reason);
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
            value->rollbackGeneration == value->generation);
  });
  if (needsTimer && !timer_->isActive()) {
    timer_->start();
  } else if (!needsTimer && timer_->isActive()) {
    timer_->stop();
  }
}

} // namespace e2c::application::swarm
//
