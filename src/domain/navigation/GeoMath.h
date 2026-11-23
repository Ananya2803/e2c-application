#pragma once

#include "domain/navigation/GeoPoint.h"

namespace e2c::domain::navigation {

inline constexpr double kEarthRadiusMeters = 6378137.0;
inline constexpr double kPi = 3.14159265358979323846;

double degreesToRadians(double degrees);
double radiansToDegrees(double radians);
// True when both values are finite and inside the WGS84 ranges latitude [-90, 90] and
// longitude [-180, 180], bounds included.
bool isValidGeoCoordinate(double latitude, double longitude);
// Wraps a finite longitude into [-180, 180]. Values already in that range are returned
// unchanged (so both -180 and 180 are preserved); out-of-range values are wrapped by whole
// turns, e.g. 181 -> -179, 360 -> 0, 540 -> 180, -540 -> -180. Non-finite input is returned as-is.
double normalizedLongitudeDegrees(double longitude);
double wrappedLongitudeDeltaDegrees(double longitude, double referenceLongitude);
double distanceMeters(const GeoPoint& lhs, const GeoPoint& rhs);

} // namespace e2c::domain::navigation
