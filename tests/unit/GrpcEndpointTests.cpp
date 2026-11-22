#include "infrastructure/vehicle/TelemetryUtils.h"
#include "ui/models/AssetLink.h"

#include <QtTest/QtTest>

using e2c::infrastructure::vehicle::nativeGrpcTargetForEndpoint;
using e2c::ui::models::AssetLink;
using e2c::ui::models::grpcEndpointForAsset;

namespace {

AssetLink assetAt(const QString& host, int port = 50051) {
  AssetLink asset;
  asset.targetIp = host;
  asset.port = port;
  return asset;
}

} // namespace

class GrpcEndpointTests : public QObject {
  Q_OBJECT

private slots:
  void ipv4IsUnchanged();
  void hostnameIsUnchanged();
  void ipv6IsBracketed();
  void bracketedIpv6IsNotDoubleBracketed();
  void ipv6ZoneIdIsPercentEncoded();
  void nativeTargetBracketsIpv6();
};

void GrpcEndpointTests::ipv4IsUnchanged() {
  const QString endpoint = grpcEndpointForAsset(assetAt("192.168.1.10", 6000));
  QCOMPARE(endpoint, QString("http://192.168.1.10:6000"));
  const QUrl url(endpoint);
  QCOMPARE(url.host(), QString("192.168.1.10"));
  QCOMPARE(url.port(), 6000);
  QCOMPARE(nativeGrpcTargetForEndpoint(url), QString("192.168.1.10:6000"));
}

void GrpcEndpointTests::hostnameIsUnchanged() {
  const QString endpoint = grpcEndpointForAsset(assetAt("drone.local"));
  QCOMPARE(endpoint, QString("http://drone.local:50051"));
  const QUrl url(endpoint);
  QCOMPARE(url.host(), QString("drone.local"));
  QCOMPARE(nativeGrpcTargetForEndpoint(url), QString("drone.local:50051"));
}

void GrpcEndpointTests::ipv6IsBracketed() {
  for (const QString host : {QString("::1"), QString("fe80::1"), QString("2001:db8::7")}) {
    const QString endpoint = grpcEndpointForAsset(assetAt(host));
    QCOMPARE(endpoint, QString("http://[%1]:50051").arg(host));
    const QUrl url(endpoint);
    QVERIFY(url.isValid());
    QCOMPARE(url.host(), host);
    QCOMPARE(url.port(), 50051);
  }
}

void GrpcEndpointTests::bracketedIpv6IsNotDoubleBracketed() {
  const QString endpoint = grpcEndpointForAsset(assetAt("[::1]", 7000));
  QCOMPARE(endpoint, QString("http://[::1]:7000"));
  const QUrl url(endpoint);
  QCOMPARE(url.host(), QString("::1"));
  QCOMPARE(url.port(), 7000);
}

void GrpcEndpointTests::ipv6ZoneIdIsPercentEncoded() {
  const QString endpoint = grpcEndpointForAsset(assetAt("fe80::1%eth0"));
  QCOMPARE(endpoint, QString("http://[fe80::1%25eth0]:50051"));
  const QUrl url(endpoint);
  QVERIFY(url.isValid());
  QCOMPARE(url.host(), QString("fe80::1%eth0"));
  QCOMPARE(url.port(), 50051);
  QCOMPARE(nativeGrpcTargetForEndpoint(url), QString("[fe80::1%eth0]:50051"));
}

void GrpcEndpointTests::nativeTargetBracketsIpv6() {
  const QUrl url(grpcEndpointForAsset(assetAt("::1")));
  QCOMPARE(nativeGrpcTargetForEndpoint(url), QString("[::1]:50051"));
}

QTEST_MAIN(GrpcEndpointTests)
#include "GrpcEndpointTests.moc"
