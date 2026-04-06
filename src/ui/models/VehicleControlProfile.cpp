#include "ui/models/VehicleControlProfile.h"

namespace e2c::ui::models {

namespace {

VehicleControlProfile buildDefaultProfile() {
  return {
      {},
      {},
      {std::vector<ControlActionSpec>{{"armSystem", "Arm System"}, {"safe", "Safe"}}, 2},
      {std::vector<ControlActionSpec>{{"startMission", "Start Mission"},
                                      {"pauseMission", "Pause"},
                                      {"resumeMission", "Resume"},
                                      {"clearQueue", "Clear Queue"}},
       2},
      {},
      {std::vector<ControlActionSpec>{
           {"setHere", "Set Here"}, {"onMap", "On Map"}, {"homeRtl", "RTL"}},
       3},
  };
}

VehicleControlProfile buildUavProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Loiter", "Mission", "RTL"};
  profile.defaultMode = "Loiter";
  profile.tactical = {std::vector<ControlActionSpec>{{"takeoff", "Takeoff"},
                                                     {"land", "Land"},
                                                     {"loiter", "Loiter"},
                                                     {"gotoLocation", "Goto Location"},
                                                     {"rtl", "RTL"}},
                      2};
  return profile;
}

VehicleControlProfile buildUsvProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Patrol", "Hold Station", "RTB"};
  profile.defaultMode = "Patrol";
  profile.tactical = {std::vector<ControlActionSpec>{{"startPatrol", "Start Patrol"},
                                                     {"holdStation", "Hold Station"},
                                                     {"gotoLocation", "Goto Location"},
                                                     {"rtb", "RTB"}},
                      2};
  return profile;
}

VehicleControlProfile buildUuvProfile() {
  auto profile = buildDefaultProfile();
  profile.modeOptions = {"Survey", "Station Keep", "Surface"};
  profile.defaultMode = "Survey";
  profile.tactical = {std::vector<ControlActionSpec>{{"surface", "Surface"},
                                                     {"gotoLocation", "Goto Location"},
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
