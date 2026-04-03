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
  std::optional<double> latitudeDeg;
  std::optional<double> longitudeDeg;
  std::optional<double> absoluteAltitudeMeters;
  std::optional<double> relativeAltitudeMeters;
  std::optional<double> headingDeg;
  std::optional<double> groundSpeedMetersPerSecond;
  std::optional<double> airspeedMetersPerSecond;
  std::optional<double> voltageVolts;
  std::optional<double> remainingPercent;
  std::optional<int> gpsFixType;
  std::optional<int> satellites;
  std::optional<double> hdop;
  std::optional<double> vdop;
  std::optional<double> rollDeg;
  std::optional<double> pitchDeg;
  std::optional<double> yawDeg;
  std::optional<double> homeLatitudeDeg;
  std::optional<double> homeLongitudeDeg;
  std::optional<double> homeAltitudeMeters;
  std::optional<bool> homeValid;
  std::optional<bool> armed;
  std::optional<std::string> flightMode;
  std::optional<std::uint64_t> timestampMs;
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
  virtual CommandResult setHoldMode() = 0;
  virtual CommandResult setMissionMode() = 0;
  virtual CommandResult setGuidedMode() = 0;

  virtual CommandResult setHome(const domain::navigation::GeoPoint& homePosition) = 0;
  virtual CommandResult gotoLocation(const domain::navigation::GeoPoint& targetLocation) = 0;

  virtual CommandResult
  uploadMission(const std::vector<domain::mission::MissionItem>& missionItems) = 0;
  virtual CommandResult startMission() = 0;
  virtual CommandResult pauseMission() = 0;
  virtual CommandResult resumeMission() = 0;
  virtual CommandResult deleteMission() = 0;

  virtual bool isConnected() const = 0;
  virtual std::optional<TelemetrySnapshot> latestTelemetry() const = 0;
};

} // namespace e2c::application::vehicle
