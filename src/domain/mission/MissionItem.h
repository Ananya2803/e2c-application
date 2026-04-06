#pragma once

#include <cstdint>

namespace e2c::domain::mission {

struct MissionItem {
  int sequence = 0;
  std::uint32_t frame = 3U;
  std::uint32_t command = 16U;
  bool current = false;
  bool autoContinue = true;
  float param1 = 0.0F;
  float param2 = 0.0F;
  float param3 = 0.0F;
  float param4 = 0.0F;
  std::int32_t latitudeDegE7 = 0;
  std::int32_t longitudeDegE7 = 0;
  float altitudeMeters = 0.0F;
  std::uint32_t missionType = 0U;
};

} // namespace e2c::domain::mission
