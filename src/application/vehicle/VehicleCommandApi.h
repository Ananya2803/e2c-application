#pragma once

#include "domain/mission/MissionItem.h"
#include "domain/navigation/GeoPoint.h"

#include <chrono>
#include <functional>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

class QObject;

namespace e2c::application::vehicle {

struct CommandResult {
  bool accepted = false;
  std::string message;
};

using CommandCallback = std::function<void(CommandResult)>;

struct TelemetrySnapshot {
  std::optional<double> latitudeDeg;
  std::optional<double> longitudeDeg;
  std::optional<double> absoluteAltitudeMeters;
  std::optional<double> relativeAltitudeMeters;
  std::optional<double> headingDeg;
  std::optional<double> groundSpeedMetersPerSecond;
  std::optional<double> airspeedMetersPerSecond;
  std::optional<double> xVelocityMetersPerSecond;
  std::optional<double> yVelocityMetersPerSecond;
  std::optional<double> zVelocityMetersPerSecond;
  std::optional<double> voltageVolts;
  std::optional<double> remainingPercent;
  std::optional<int> gpsFixType;
  std::optional<int> satellites;
  std::optional<double> hdop;
  std::optional<double> vdop;
  std::optional<double> rollDeg;
  std::optional<double> pitchDeg;
  std::optional<double> yawDeg;
  std::optional<int> statusSeverity;
  std::optional<std::string> statusMessage;
  std::optional<bool> linkConnected;
  std::optional<int> linkRssi;
  std::optional<int> linkLatencyMs;
  std::optional<double> homeLatitudeDeg;
  std::optional<double> homeLongitudeDeg;
  std::optional<double> homeAltitudeMeters;
  std::optional<bool> homeValid;
  std::optional<bool> armed;
  std::optional<std::string> flightMode;
  std::optional<std::uint64_t> timestampMs;
  // Local receipt time assigned by the command client. Unlike timestampMs,
  // this uses the GCS monotonic clock and is safe for freshness checks.
  std::optional<std::chrono::steady_clock::time_point> receivedAt;
};

class VehicleCommandApi {
public:
  virtual ~VehicleCommandApi() = default;

  virtual CommandResult connect(const std::string& connectionString) = 0;
  virtual CommandResult disconnect() = 0;

  virtual CommandResult arm(bool force) = 0;
  virtual void armAsync(bool force, QObject* context, CommandCallback callback) = 0;
  virtual CommandResult disarm(bool force) = 0;
  virtual void disarmAsync(bool force, QObject* context, CommandCallback callback) = 0;
  virtual CommandResult takeoff(double altitudeMeters) = 0;
  virtual void takeoffAsync(double altitudeMeters, QObject* context, CommandCallback callback) = 0;
  virtual CommandResult setLandMode() = 0;
  virtual void setLandModeAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult setReturnMode() = 0;
  virtual void setReturnModeAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult setHoldMode() = 0;
  virtual void setHoldModeAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult setMissionMode() = 0;
  virtual void setMissionModeAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult setGuidedMode() = 0;

  virtual CommandResult setHome(const domain::navigation::GeoPoint& homePosition) = 0;
  virtual void setHomeAsync(const domain::navigation::GeoPoint& homePosition, QObject* context,
                            CommandCallback callback) = 0;
  virtual CommandResult gotoLocation(const domain::navigation::GeoPoint& targetLocation) = 0;
  virtual void gotoLocationAsync(const domain::navigation::GeoPoint& targetLocation,
                                 QObject* context, CommandCallback callback) = 0;

  virtual CommandResult
  uploadMission(const std::vector<domain::mission::MissionItem>& missionItems) = 0;
  virtual void uploadMissionAsync(const std::vector<domain::mission::MissionItem>& missionItems,
                                  QObject* context, CommandCallback callback) = 0;
  virtual CommandResult startMission() = 0;
  virtual void startMissionAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult pauseMission() = 0;
  virtual void pauseMissionAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult resumeMission() = 0;
  virtual void resumeMissionAsync(QObject* context, CommandCallback callback) = 0;
  virtual CommandResult deleteMission() = 0;
  virtual void deleteMissionAsync(QObject* context, CommandCallback callback) = 0;

  virtual bool isConnected() const = 0;
  virtual std::optional<TelemetrySnapshot> latestTelemetry() const = 0;
};

} // namespace e2c::application::vehicle
