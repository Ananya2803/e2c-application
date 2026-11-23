#include "domain/navigation/GeoMath.h"

#include <algorithm>
#include <cmath>

namespace e2c::domain::navigation {

double degreesToRadians(double degrees) {
  return degrees * kPi / 180.0;
}

double radiansToDegrees(double radians) {
  return radians * 180.0 / kPi;
}

bool isValidGeoCoordinate(double latitude, double longitude) {
  return std::isfinite(latitude) && std::isfinite(longitude) && latitude >= -90.0 &&
         latitude <= 90.0 && longitude >= -180.0 && longitude <= 180.0;
}

double normalizedLongitudeDegrees(double longitude) {
  if (!std::isfinite(longitude) || (longitude >= -180.0 && longitude <= 180.0)) {
    return longitude;
  }
  double wrapped = std::fmod(longitude, 360.0);
  if (wrapped > 180.0) {
    wrapped -= 360.0;
  } else if (wrapped < -180.0) {
    wrapped += 360.0;
  }
  return wrapped;
}

double wrappedLongitudeDeltaDegrees(double longitude, double referenceLongitude) {
  double delta = std::fmod(longitude - referenceLongitude + 540.0, 360.0) - 180.0;
  if (delta == -180.0 && longitude - referenceLongitude > 0.0) {
    delta = 180.0;
  }
  return delta;
}

double distanceMeters(const GeoPoint& lhs, const GeoPoint& rhs) {
  const double latitude1 = degreesToRadians(lhs.latitude);
  const double latitude2 = degreesToRadians(rhs.latitude);
  const double latitudeDelta = latitude2 - latitude1;
  const double longitudeDelta =
      degreesToRadians(wrappedLongitudeDeltaDegrees(rhs.longitude, lhs.longitude));
  const double haversine = std::sin(latitudeDelta / 2.0) * std::sin(latitudeDelta / 2.0) +
                           std::cos(latitude1) * std::cos(latitude2) *
                               std::sin(longitudeDelta / 2.0) * std::sin(longitudeDelta / 2.0);
  return 2.0 * kEarthRadiusMeters *
         std::atan2(std::sqrt(haversine), std::sqrt(std::max(0.0, 1.0 - haversine)));
}

} // namespace e2c::domain::navigation
