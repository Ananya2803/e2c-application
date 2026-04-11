#pragma once

#include <cstdint>

namespace e2c::domain::mission {

inline constexpr std::uint32_t kMavFrameGlobalRelativeAlt = 3U;
inline constexpr std::uint32_t kMavCmdNavWaypoint = 16U;
inline constexpr std::uint32_t kMavMissionTypeStandard = 0U;

struct MissionItem {
  std::uint16_t sequence = 0U;
  std::uint32_t frame = kMavFrameGlobalRelativeAlt;
  std::uint32_t command = kMavCmdNavWaypoint;
  bool current = false;
  bool autoContinue = true;
  float param1 = 0.0F;
  float param2 = 0.0F;
  float param3 = 0.0F;
  float param4 = 0.0F;
  std::int32_t latitudeDegE7 = 0;
  std::int32_t longitudeDegE7 = 0;
  float altitudeMeters = 0.0F;
  std::uint32_t missionType = kMavMissionTypeStandard;
};

} // namespace e2c::domain::mission
