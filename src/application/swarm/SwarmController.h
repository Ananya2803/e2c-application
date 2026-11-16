#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "domain/swarm/Boids.h"

#include <QHash>
#include <QObject>
#include <QSet>
#include <QString>

#include <functional>
#include <cstdint>
#include <memory>
#include <optional>
#include <vector>

class QTimer;

namespace e2c::application::swarm {

struct SwarmAssetHandle {
  QString id;
  QString callsign;
  QString assetTypeId;
  vehicle::VehicleCommandApi* api = nullptr;
};

class SwarmController : public QObject {
  Q_OBJECT

public:
  using AssetLookup = std::function<std::optional<SwarmAssetHandle>(const QString& assetId)>;

  explicit SwarmController(AssetLookup assetLookup, QObject* parent = nullptr);

  bool createGroup(const domain::swarm::SwarmDefinition& definition, QString* error = nullptr);
  bool deleteGroup(const QString& groupId, QString* error = nullptr);
  bool updateConfiguration(const QString& groupId, double separationMeters,
                           double maximumSpeedMetersPerSecond, QString* error = nullptr);
  bool setDestination(const QString& groupId, const domain::navigation::GeoPoint& destination,
                      std::optional<double> commonRelativeAltitudeMeters, QString* error = nullptr);
  bool configureAndStart(const QString& groupId, double separationMeters,
                         double maximumSpeedMetersPerSecond,
                         const domain::navigation::GeoPoint& destination,
                         std::optional<double> commonRelativeAltitudeMeters,
                         QString* error = nullptr);

  std::vector<domain::swarm::SwarmDefinition> groups() const;
  std::optional<domain::swarm::SwarmDefinition> group(const QString& groupId) const;
  domain::swarm::SwarmRunState state(const QString& groupId) const;
  QString statusMessage(const QString& groupId) const;
  QString lastError(const QString& groupId) const;
  QString activeGroupForAsset(const QString& assetId) const;
  bool isAssetControlled(const QString& assetId) const;

  bool start(const QString& groupId, QString* error = nullptr);
  bool arm(const QString& groupId, QString* error = nullptr);
  bool takeoff(const QString& groupId, double commonRelativeAltitudeMeters,
               QString* error = nullptr);
  bool land(const QString& groupId, QString* error = nullptr);
  bool disarm(const QString& groupId, QString* error = nullptr);
  bool returnToLaunch(const QString& groupId, QString* error = nullptr);
  void stop(const QString& groupId, const QString& reason = QString());
  void retryHold(const QString& groupId);
  void removeAsset(const QString& assetId);
  void stopAll();

signals:
  void groupsChanged();
  void groupChanged(const QString& groupId);

private:
  struct Runtime;

  std::shared_ptr<Runtime> runtime(const QString& groupId) const;
  bool validateDefinition(const domain::swarm::SwarmDefinition& definition, QString* error) const;
  bool validateStart(const Runtime& runtime, QString* error) const;
  std::optional<vehicle::TelemetrySnapshot> freshTelemetry(const QString& assetId,
                                                           QString* error = nullptr) const;
  std::optional<vehicle::TelemetrySnapshot> freshTelemetry(const SwarmAssetHandle& asset,
                                                           QString* error = nullptr) const;
  void beginArmStage(const std::shared_ptr<Runtime>& runtime);
  void beginAltitudeStage(const std::shared_ptr<Runtime>& runtime);
  void checkPreparation(const std::shared_ptr<Runtime>& runtime);
  void beginRunning(const std::shared_ptr<Runtime>& runtime);
  void tickRunning(const std::shared_ptr<Runtime>& runtime);
  void dispatchRollingGoto(const std::shared_ptr<Runtime>& runtime, std::uint64_t generation,
                           const SwarmAssetHandle& member,
                           const domain::navigation::GeoPoint& target, int attempt);
  void tickReturning(const std::shared_ptr<Runtime>& runtime);
  bool dispatchGroupCommand(
      const std::shared_ptr<Runtime>& runtime, const QString& commandName,
      const std::vector<SwarmAssetHandle>& members,
      const std::function<void(const SwarmAssetHandle&, vehicle::CommandCallback)>& dispatch,
      domain::swarm::SwarmRunState finalState, QString* error);
  void fail(const std::shared_ptr<Runtime>& runtime, const QString& reason);
  void hold(const std::shared_ptr<Runtime>& runtime, domain::swarm::SwarmRunState finalState,
            const QString& reason);
  void beginPreparationRollback(
      const std::shared_ptr<Runtime>& runtime, const QString& reason,
      domain::swarm::SwarmRunState finalState = domain::swarm::SwarmRunState::Faulted);
  void checkPreparationRollback(const std::shared_ptr<Runtime>& runtime,
                                std::uint64_t rollbackGeneration);
  void finishPreparationRollback(const std::shared_ptr<Runtime>& runtime,
                                 std::uint64_t rollbackGeneration);
  void onTick();
  void notify(const std::shared_ptr<Runtime>& runtime);
  void updateTimerActivity();

  AssetLookup assetLookup_;
  QHash<QString, std::shared_ptr<Runtime>> runtimes_;
  QTimer* timer_ = nullptr;
};

} // namespace e2c::application::swarm
