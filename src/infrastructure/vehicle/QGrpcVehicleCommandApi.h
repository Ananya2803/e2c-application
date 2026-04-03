#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "drone/drone_service.qpb.h"

#include <memory>
#include <optional>
#include <string>

class QAbstractGrpcChannel;
class QGrpcServerStream;

namespace drone {
namespace DroneService {
class Client;
} // namespace DroneService
} // namespace drone

namespace e2c::infrastructure::vehicle {

class QGrpcVehicleCommandApi : public application::vehicle::VehicleCommandApi {
public:
  QGrpcVehicleCommandApi();
  ~QGrpcVehicleCommandApi() override;

  application::vehicle::CommandResult connect(const std::string& connectionString) override;
  application::vehicle::CommandResult disconnect() override;

  application::vehicle::CommandResult arm(bool force) override;
  application::vehicle::CommandResult disarm(bool force) override;
  application::vehicle::CommandResult takeoff(double altitudeMeters) override;
  application::vehicle::CommandResult setLandMode() override;
  application::vehicle::CommandResult setReturnMode() override;
  application::vehicle::CommandResult setHoldMode() override;
  application::vehicle::CommandResult setMissionMode() override;
  application::vehicle::CommandResult setGuidedMode() override;

  application::vehicle::CommandResult
  setHome(const domain::navigation::GeoPoint& homePosition) override;
  application::vehicle::CommandResult
  gotoLocation(const domain::navigation::GeoPoint& targetLocation) override;

  application::vehicle::CommandResult
  uploadMission(const std::vector<domain::mission::MissionItem>& missionItems) override;
  application::vehicle::CommandResult startMission() override;
  application::vehicle::CommandResult deleteMission() override;
  std::optional<application::vehicle::TelemetrySnapshot> latestTelemetry() const override;

private:
  application::vehicle::CommandResult notImplemented(const char* actionName) const;

  std::shared_ptr<QAbstractGrpcChannel> channel_;
  std::unique_ptr<drone::DroneService::Client> client_;
  std::unique_ptr<QGrpcServerStream> telemetryStream_;
  std::optional<drone::Telemetry> latestTelemetry_;
  std::string connectedEndpoint_;
};

} // namespace e2c::infrastructure::vehicle
