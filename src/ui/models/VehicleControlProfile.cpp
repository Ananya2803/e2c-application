#include "ui/models/VehicleControlProfile.h"

namespace e2c::ui::models {

namespace {

VehicleControlProfile buildDefaultProfile() {
  return {
      {},
      {},
      {std::vector<ControlActionSpec>{{"armSystem", "Arm System"}, {"safe", "Safe"}}, 2},
      {std::vector<ControlActionSpec>{{"skipCurrent", "Skip Current"},
                                      {"clearQueue", "Clear Queue"}},
       2},
      {},
      {std::vector<ControlActionSpec>{{"setHere", "Set Here"},
                                      {"onMap", "On Map"},
                                      {"homeRtl", "RTL"}},
       3},
  };
}

VehicleControlProfile buildUavProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Loiter", "Guided", "Mission", "RTL"};
  profile.defaultMode = "Loiter";
  profile.tactical = {std::vector<ControlActionSpec>{{"takeoff", "Takeoff"},
                                                     {"land", "Land"},
                                                     {"loiter", "Loiter"},
                                                     {"rtl", "RTL"}},
                      2};
  return profile;
}

VehicleControlProfile buildUsvProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Patrol", "Hold Station", "Intercept", "RTB"};
  profile.defaultMode = "Patrol";
  profile.tactical = {std::vector<ControlActionSpec>{{"startPatrol", "Start Patrol"},
                                                     {"holdStation", "Hold Station"},
                                                     {"intercept", "Intercept"},
                                                     {"rtb", "RTB"}},
                      2};
  return profile;
}

VehicleControlProfile buildUuvProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Survey", "Station Keep", "Surface", "Dive"};
  profile.defaultMode = "Survey";
  profile.tactical = {std::vector<ControlActionSpec>{{"surface", "Surface"},
                                                     {"diveToDepth", "Dive To Depth"},
                                                     {"pingSonar", "Ping Sonar"},
                                                     {"abortDive", "Abort Dive"}},
                      2};
  return profile;
}

} // namespace

const VehicleControlProfile& defaultVehicleControlProfile() {
  static const VehicleControlProfile kProfile = buildDefaultProfile();
  return kProfile;
}

const VehicleControlProfile& vehicleControlProfileForAssetType(const QString& assetTypeId) {
  static const VehicleControlProfile kDefaultProfile = buildDefaultProfile();
  static const VehicleControlProfile kUavProfile = buildUavProfile();
  static const VehicleControlProfile kUsvProfile = buildUsvProfile();
  static const VehicleControlProfile kUuvProfile = buildUuvProfile();

  if (assetTypeId == "uav") {
    return kUavProfile;
  }

  if (assetTypeId == "usv") {
    return kUsvProfile;
  }

  if (assetTypeId == "uuv") {
    return kUuvProfile;
  }

  return kDefaultProfile;
}

} // namespace e2c::ui::models
