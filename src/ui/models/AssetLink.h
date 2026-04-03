#pragma once

#include <QString>
#include <QMetaType>

namespace e2c::ui::models {

struct AssetLink {
  QString callsign;
  QString assetTypeId;
  int sysId = 1;
  QString linkType;
  QString targetIp;
  int port = 50051;
  QString id;
};

} // namespace e2c::ui::models

Q_DECLARE_METATYPE(e2c::ui::models::AssetLink)
