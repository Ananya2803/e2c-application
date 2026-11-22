#include "application/vehicle/VehicleCommandSupport.h"

namespace e2c::application::vehicle {

bool hasVehicleCommandBackend(const QString& assetTypeId) {
  const QString id = assetTypeId.trimmed();
  return id.isEmpty() || id.compare(QStringLiteral("uav"), Qt::CaseInsensitive) == 0 ||
         id.compare(QStringLiteral("usv"), Qt::CaseInsensitive) == 0;
}

} // namespace e2c::application::vehicle
