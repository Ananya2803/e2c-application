#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "e2c/gcs/asset/uav/common/command.qpb.h"

#include <QtCore/QString>
#include <QtCore/QPointer>

#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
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
  // Returns the active native gRPC state under stateMutex_, or nullptr when the
  // native backend is not in use. Holding the returned shared_ptr keeps the
  // state alive for the duration of a call even if disconnect() swaps it out.
  std::shared_ptr<NativeGrpcState> activeNativeState() const;
  // Runs `work` on a tracked worker thread and posts its result back through the
  // caller's context. Workers are counted so the destructor can wait for any
  // in-flight call to finish before tearing the object down (prevents the
  // detached-thread use-after-free).
  template <typename Work>
  void invokeNativeAsync(QObject* context, std::weak_ptr<int> lifetimeGuard,
                         application::vehicle::CommandCallback callback, Work&& work);
  // Sends the unary command `Command` (a descriptor in the .cpp) with `args` over whichever
  // backend is active. The async form runs `syncCall` (the matching sync method) on a worker
  // thread for the native backend, and uses the Qt client's async call otherwise.
  template <typename Command, typename... Args>
  application::vehicle::CommandResult sendCommand(const Args&... args);
  template <typename Command, typename SyncCall, typename... Args>
  void sendCommandAsync(QObject* context, CommandCallback callback, SyncCall&& syncCall,
                        const Args&... args);
  bool usesUsvProto() const;
  bool usesSupportedProto() const;

  std::shared_ptr<QAbstractGrpcChannel> channel_;
  std::unique_ptr<drone::UavService::Client> client_;
  std::unique_ptr<QGrpcServerStream> telemetryStream_;
  // Guards the cross-thread connection state below (backend_, nativeGrpc_,
  // connected_, connectedEndpoint_, latestTelemetry_). nativeGrpc_ is a
  // shared_ptr so a worker can hold a strong reference for the length of an RPC
  // while disconnect() concurrently swaps the member out.
  mutable std::mutex stateMutex_;
  std::shared_ptr<NativeGrpcState> nativeGrpc_;
  std::optional<application::vehicle::TelemetrySnapshot> latestTelemetry_;
  std::string connectedEndpoint_;
  Backend backend_ = Backend::None;
  bool connected_ = false;
  std::uint64_t connectAttemptId_ = 0;
  QPointer<QObject> pendingHandshakeContext_;
  QPointer<QTimer> pendingHandshakeTimer_;
  std::shared_ptr<int> lifetimeGuard_ = std::make_shared<int>(0);
  // Tracks in-flight invokeNativeAsync workers so the destructor can wait them
  // out before destroying the object the workers dereference.
  std::mutex asyncWorkersMutex_;
  std::condition_variable asyncWorkersCv_;
  int activeAsyncWorkers_ = 0;
  QString assetTypeId_;
};

} // namespace e2c::infrastructure::vehicle
