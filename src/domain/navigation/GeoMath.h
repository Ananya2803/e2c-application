#pragma once

#include "domain/navigation/GeoPoint.h"

namespace e2c::domain::navigation {

inline constexpr double kEarthRadiusMeters = 6378137.0;
inline constexpr double kPi = 3.14159265358979323846;

double degreesToRadians(double degrees);
double radiansToDegrees(double radians);
double wrappedLongitudeDeltaDegrees(double longitude, double referenceLongitude);
double distanceMeters(const GeoPoint& lhs, const GeoPoint& rhs);

} // namespace e2c::domain::navigation
