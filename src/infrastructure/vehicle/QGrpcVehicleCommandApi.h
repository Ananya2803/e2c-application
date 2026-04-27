#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "e2c/gcs/asset/uav/common/command.qpb.h"

#include <QtCore/QString>
#include <QtCore/QPointer>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

class QAbstractGrpcChannel;
class QGrpcServerStream;
class QObject;
class QTimer;

namespace e2c::gcs::asset::uav::common::UavService {
class Client;
} // namespace e2c::gcs::asset::uav::common::UavService

namespace drone = ::e2c::gcs::asset::uav::common;

namespace e2c::infrastructure::vehicle {

struct NativeGrpcState;

// QGrpcVehicleCommandApi implements the generic VehicleCommandApi contract and
// also exposes the implementation-specific connectAsync helper. Callers should
// use connectAsync only through QGrpcVehicleCommandApi; VehicleCommandApi does
// not declare that method and does not promise async connection support.
class QGrpcVehicleCommandApi : public application::vehicle::VehicleCommandApi {
public:
  using ConnectCallback = application::vehicle::CommandCallback;
  using CommandCallback = application::vehicle::CommandCallback;

  explicit QGrpcVehicleCommandApi(QString assetTypeId = QStringLiteral("uav"));
  ~QGrpcVehicleCommandApi() override;

  application::vehicle::CommandResult connect(const std::string& connectionString) override;
  // Implementation-specific async connect entry point; not part of VehicleCommandApi.
  void connectAsync(const std::string& connectionString, QObject* context,
                    ConnectCallback callback);
  application::vehicle::CommandResult disconnect() override;

  application::vehicle::CommandResult arm(bool force) override;
  void armAsync(bool force, QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult disarm(bool force) override;
  void disarmAsync(bool force, QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult takeoff(double altitudeMeters) override;
  void takeoffAsync(double altitudeMeters, QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult setLandMode() override;
  void setLandModeAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult setReturnMode() override;
  void setReturnModeAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult setHoldMode() override;
  void setHoldModeAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult setMissionMode() override;
  void setMissionModeAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult setGuidedMode() override;

  application::vehicle::CommandResult
  setHome(const domain::navigation::GeoPoint& homePosition) override;
  void setHomeAsync(const domain::navigation::GeoPoint& homePosition, QObject* context,
                    CommandCallback callback) override;
  application::vehicle::CommandResult
  gotoLocation(const domain::navigation::GeoPoint& targetLocation) override;
  void gotoLocationAsync(const domain::navigation::GeoPoint& targetLocation, QObject* context,
                         CommandCallback callback) override;

  application::vehicle::CommandResult
  uploadMission(const std::vector<domain::mission::MissionItem>& missionItems) override;
  void uploadMissionAsync(const std::vector<domain::mission::MissionItem>& missionItems,
                          QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult startMission() override;
  void startMissionAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult pauseMission() override;
  void pauseMissionAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult resumeMission() override;
  void resumeMissionAsync(QObject* context, CommandCallback callback) override;
  application::vehicle::CommandResult deleteMission() override;
  void deleteMissionAsync(QObject* context, CommandCallback callback) override;
  bool isConnected() const override;
  std::optional<application::vehicle::TelemetrySnapshot> latestTelemetry() const override;

private:
  enum class Backend {
    None,
    Qt,
    Native,
  };

  application::vehicle::CommandResult notImplemented(const char* actionName) const;
  void attachTelemetryStreamHandlers();
  void clearPendingHandshake();
  application::vehicle::CommandResult connectWithNativeGrpc(const std::string& connectionString);
  void connectWithNativeGrpcAsync(const std::string& connectionString, QObject* context,
                                  ConnectCallback callback);
  application::vehicle::CommandResult disconnectNativeGrpc();
  bool usesUsvProto() const;
  bool usesSupportedProto() const;

  std::shared_ptr<QAbstractGrpcChannel> channel_;
  std::unique_ptr<drone::UavService::Client> client_;
  std::unique_ptr<QGrpcServerStream> telemetryStream_;
  std::unique_ptr<NativeGrpcState> nativeGrpc_;
  std::optional<application::vehicle::TelemetrySnapshot> latestTelemetry_;
  std::string connectedEndpoint_;
  Backend backend_ = Backend::None;
  bool connected_ = false;
  std::uint64_t connectAttemptId_ = 0;
  QPointer<QObject> pendingHandshakeContext_;
  QPointer<QTimer> pendingHandshakeTimer_;
  std::shared_ptr<int> lifetimeGuard_ = std::make_shared<int>(0);
  QString assetTypeId_;
};

} // namespace e2c::infrastructure::vehicle
