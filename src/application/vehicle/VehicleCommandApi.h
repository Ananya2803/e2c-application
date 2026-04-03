#pragma once

#include "domain/mission/MissionItem.h"
#include "domain/navigation/GeoPoint.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace e2c::application::vehicle {

struct CommandResult {
  bool accepted = false;
  std::string message;
};

struct TelemetrySnapshot {
  double latitudeDeg = 0.0;
  double longitudeDeg = 0.0;
  double absoluteAltitudeMeters = 0.0;
  double relativeAltitudeMeters = 0.0;
  double voltageVolts = 0.0;
  double remainingPercent = 0.0;
  int gpsFixType = 0;
  int satellites = 0;
  double hdop = 0.0;
  double vdop = 0.0;
  double rollDeg = 0.0;
  double pitchDeg = 0.0;
  double yawDeg = 0.0;
  double homeLatitudeDeg = 0.0;
  double homeLongitudeDeg = 0.0;
  double homeAltitudeMeters = 0.0;
  bool homeValid = false;
  std::string flightMode;
  std::uint64_t timestampMs = 0;
};

class VehicleCommandApi {
public:
  virtual ~VehicleCommandApi() = default;

  virtual CommandResult connect(const std::string& connectionString) = 0;
  virtual CommandResult disconnect() = 0;

  virtual CommandResult arm(bool force) = 0;
  virtual CommandResult disarm(bool force) = 0;
  virtual CommandResult takeoff(double altitudeMeters) = 0;
  virtual CommandResult setLandMode() = 0;
  virtual CommandResult setReturnMode() = 0;
  virtual CommandResult setholdMode() = 0;
  virtual CommandResult setMissionMode() = 0;
  virtual CommandResult setGuidedMode() = 0;

  virtual CommandResult setHome(const domain::navigation::GeoPoint& homePosition) = 0;
  virtual CommandResult gotoLocation(const domain::navigation::GeoPoint& targetLocation) = 0;

  virtual CommandResult
  uploadMission(const std::vector<domain::mission::MissionItem>& missionItems) = 0;
  virtual CommandResult startMission() = 0;
  virtual CommandResult deleteMission() = 0;

  virtual std::optional<TelemetrySnapshot> latestTelemetry() const = 0;
};

} // namespace e2c::application::vehicle
