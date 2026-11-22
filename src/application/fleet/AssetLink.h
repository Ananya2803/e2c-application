#pragma once

#include <QHostAddress>
#include <QString>
#include <QMetaType>

/**
 * Represents a network link to an asset including identification and connection parameters.
 *
 * Contains human- and system-facing identifiers plus addressing information required to
 * connect to or reference the asset.
 *
 * @var QString callsign Human-readable callsign for the asset.
 * @var QString assetTypeId Identifier of the asset's type.
 * @var int sysId Numeric system identifier; defaults to 1.
 * @var QString linkType Semantic type of the link (protocol or role).
 * @var QString targetIp IP address or hostname of the target endpoint.
 * @var int port Network port for the connection; defaults to 50051.
 * @var QString id Unique identifier for this AssetLink instance.
 * @var QString videoStreamUrl Relay-provided SRT stream URL mapped to this asset.
 */
namespace e2c::application::fleet {

struct AssetLink {
  QString callsign;
  QString assetTypeId;
  int sysId = 1;
  QString linkType;
  QString targetIp;
  int port = 50051;
  QString id;
  QString videoStreamUrl;
  bool managedPlatform = false;
  QString platformId;
};

inline bool requiresTargetEndpoint(const QString& linkType) {
  return linkType.compare("TCP", Qt::CaseInsensitive) == 0 ||
         linkType.compare("UDP", Qt::CaseInsensitive) == 0;
}

inline QString networkEndpointKey(const QString& targetIp, int port) {
  return QString("[%1]:%2").arg(targetIp.trimmed().toLower()).arg(port);
}

inline QString networkEndpointKey(const AssetLink& asset) {
  return networkEndpointKey(asset.targetIp, asset.port);
}

// Builds the gRPC endpoint URL for an asset. IPv6 literals are bracketed (RFC 3986) and a zone
// id's '%' is percent-encoded as '%25' (RFC 6874). IPv4 addresses and hostnames are unchanged.
inline QString grpcEndpointForAsset(const AssetLink& asset) {
  QString host = asset.targetIp.trimmed();
  if (host.startsWith('[') && host.endsWith(']')) {
    host = host.mid(1, host.size() - 2);
  }

  QHostAddress address;
  if (address.setAddress(host) && address.protocol() == QAbstractSocket::IPv6Protocol) {
    host.replace('%', QStringLiteral("%25"));
    return QString("http://[%1]:%2").arg(host).arg(asset.port);
  }

  return QString("http://%1:%2").arg(asset.targetIp).arg(asset.port);
}

inline bool assetLinksMatch(const AssetLink& lhs, const AssetLink& rhs) {
  if (!lhs.id.isEmpty() && !rhs.id.isEmpty()) {
    return lhs.id == rhs.id;
  }

  return lhs.callsign == rhs.callsign && lhs.assetTypeId == rhs.assetTypeId &&
         lhs.sysId == rhs.sysId && lhs.linkType == rhs.linkType && lhs.targetIp == rhs.targetIp &&
         lhs.port == rhs.port && lhs.videoStreamUrl == rhs.videoStreamUrl;
}

} // namespace e2c::application::fleet

Q_DECLARE_METATYPE(e2c::application::fleet::AssetLink)
