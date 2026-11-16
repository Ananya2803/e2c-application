#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "application/voice/AssetDirectory.h"

#include <QString>

#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace e2c::testhelpers {

// Records the last command invoked and completes callbacks synchronously with `nextResult`.
class FakeVehicleCommandApi : public application::vehicle::VehicleCommandApi {
public:
  using CommandResult = application::vehicle::CommandResult;
  using CommandCallback = application::vehicle::CommandCallback;
  using TelemetrySnapshot = application::vehicle::TelemetrySnapshot;

  CommandResult nextResult{true, "accepted"};
  bool connected = true;
  std::optional<TelemetrySnapshot> telemetry;

  QString lastCommand;
  bool lastForce = false;
  double lastAltitudeMeters = 0.0;
  domain::navigation::GeoPoint lastTarget;
  int commandCount = 0;

  CommandResult connect(const std::string&) override {
    return record("connect");
  }
  CommandResult disconnect() override {
    return record("disconnect");
  }

  CommandResult arm(bool force) override {
    lastForce = force;
    return record("arm");
  }
  void armAsync(bool force, QObject*, CommandCallback callback) override {
    callback(arm(force));
  }
  CommandResult disarm(bool force) override {
    lastForce = force;
    return record("disarm");
  }
  void disarmAsync(bool force, QObject*, CommandCallback callback) override {
    callback(disarm(force));
  }
  CommandResult takeoff(double altitudeMeters) override {
    lastAltitudeMeters = altitudeMeters;
    return record("takeoff");
  }
  void takeoffAsync(double altitudeMeters, QObject*, CommandCallback callback) override {
    callback(takeoff(altitudeMeters));
  }
  CommandResult setLandMode() override {
    return record("setLandMode");
  }
  void setLandModeAsync(QObject*, CommandCallback callback) override {
    callback(setLandMode());
  }
  CommandResult setReturnMode() override {
    return record("setReturnMode");
  }
  void setReturnModeAsync(QObject*, CommandCallback callback) override {
    callback(setReturnMode());
  }
  CommandResult setHoldMode() override {
    return record("setHoldMode");
  }
  void setHoldModeAsync(QObject*, CommandCallback callback) override {
    callback(setHoldMode());
  }
  CommandResult setMissionMode() override {
    return record("setMissionMode");
  }
  void setMissionModeAsync(QObject*, CommandCallback callback) override {
    callback(setMissionMode());
  }
  CommandResult setGuidedMode() override {
    return record("setGuidedMode");
  }

  CommandResult setHome(const domain::navigation::GeoPoint& homePosition) override {
    lastTarget = homePosition;
    return record("setHome");
  }
  void setHomeAsync(const domain::navigation::GeoPoint& homePosition, QObject*,
                    CommandCallback callback) override {
    callback(setHome(homePosition));
  }
  CommandResult gotoLocation(const domain::navigation::GeoPoint& targetLocation) override {
    lastTarget = targetLocation;
    return record("gotoLocation");
  }
  void gotoLocationAsync(const domain::navigation::GeoPoint& targetLocation, QObject*,
                         CommandCallback callback) override {
    callback(gotoLocation(targetLocation));
  }

  CommandResult uploadMission(const std::vector<domain::mission::MissionItem>&) override {
    return record("uploadMission");
  }
  void uploadMissionAsync(const std::vector<domain::mission::MissionItem>& missionItems, QObject*,
                          CommandCallback callback) override {
    callback(uploadMission(missionItems));
  }
  CommandResult startMission() override {
    return record("startMission");
  }
  void startMissionAsync(QObject*, CommandCallback callback) override {
    callback(startMission());
  }
  CommandResult pauseMission() override {
    return record("pauseMission");
  }
  void pauseMissionAsync(QObject*, CommandCallback callback) override {
    callback(pauseMission());
  }
  CommandResult resumeMission() override {
    return record("resumeMission");
  }
  void resumeMissionAsync(QObject*, CommandCallback callback) override {
    callback(resumeMission());
  }
  CommandResult deleteMission() override {
    return record("deleteMission");
  }
  void deleteMissionAsync(QObject*, CommandCallback callback) override {
    callback(deleteMission());
  }

  bool isConnected() const override {
    return connected;
  }
  std::optional<TelemetrySnapshot> latestTelemetry() const override {
    return telemetry;
  }

private:
  CommandResult record(const char* command) {
    lastCommand = command;
    ++commandCount;
    return nextResult;
  }
};

class FakeAssetDirectory : public application::voice::AssetDirectory {
public:
  std::vector<application::voice::VoiceAssetInfo> assets;
  std::map<QString, application::vehicle::VehicleCommandApi*> apis;

  std::vector<application::voice::VoiceAssetInfo> listAssets() const override {
    return assets;
  }

  application::vehicle::VehicleCommandApi* apiForCallsign(const QString& callsign) override {
    const auto it = apis.find(callsign);
    return it == apis.end() ? nullptr : it->second;
  }
};

inline application::voice::VoiceAssetInfo makeUavAsset(const QString& callsign,
                                                       bool selected = false) {
  application::voice::VoiceAssetInfo info;
  info.assetId = callsign + "-id";
  info.callsign = callsign;
  info.assetTypeId = "uav";
  info.isSelected = selected;
  info.isConnected = true;
  info.supportedActionIds = {"armSystem",     "safe",       "startMission", "pauseMission",
                             "resumeMission", "clearQueue", "setHere",      "onMap",
                             "homeRtl",       "takeoff",    "land",         "loiter",
                             "gotoLocation",  "rtl"};
  return info;
}

inline application::voice::VoiceAssetInfo makeUsvAsset(const QString& callsign,
                                                       bool selected = false) {
  application::voice::VoiceAssetInfo info;
  info.assetId = callsign + "-id";
  info.callsign = callsign;
  info.assetTypeId = "usv";
  info.isSelected = selected;
  info.isConnected = true;
  info.supportedActionIds = {
      "armSystem",   "safe",         "startMission", "pauseMission", "resumeMission",
      "clearQueue",  "setHere",      "onMap",        "homeRtl",      "startPatrol",
      "holdStation", "gotoLocation", "rtb"};
  return info;
}

} // namespace e2c::testhelpers
