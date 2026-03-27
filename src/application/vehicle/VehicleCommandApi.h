#pragma once

#include "domain/mission/MissionItem.h"
#include "domain/navigation/GeoPoint.h"

#include <string>
#include <vector>

namespace e2c::application::vehicle {

struct CommandResult {
  bool accepted = false;
  std::string message;
};

class VehicleCommandApi {
public:
  virtual ~VehicleCommandApi() = default;

  virtual CommandResult connect(const std::string &connectionString) = 0;
  virtual CommandResult disconnect() = 0;

  virtual CommandResult arm(bool force) = 0;
  virtual CommandResult disarm(bool force) = 0;
  virtual CommandResult takeoff(double altitudeMeters) = 0;
  virtual CommandResult setLandMode() = 0;
  virtual CommandResult setReturnMode() = 0;
  virtual CommandResult setholdMode() = 0;
  virtual CommandResult setMissionMode() = 0;
  virtual CommandResult setGuidedMode() = 0;

  virtual CommandResult
  setHome(const domain::navigation::GeoPoint &homePosition) = 0;
  virtual CommandResult
  gotoLocation(const domain::navigation::GeoPoint &targetLocation) = 0;

  virtual CommandResult uploadMission(
      const std::vector<domain::mission::MissionItem> &missionItems) = 0;
  virtual CommandResult startMission() = 0;
  virtual CommandResult deleteMission() = 0;
};

} // namespace e2c::application::vehicle
