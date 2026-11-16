#pragma once

#include <QObject>
#include <QString>
#include <QStringList>
#include <QVector>

#include <functional>

namespace e2c::application::platform {

enum class VehicleTransport { UdpListener, Serial };

struct PlatformDefinition {
  QString id;
  QString displayName;
  QString assetTypeId;
  QString composeService;
  QString buildContext;
  QString image;
  int grpcContainerPort = 0;
  int mavlinkContainerPort = 0;
  bool supportsUdp = false;
  bool supportsSerial = false;
};

struct PlatformStartRequest {
  QString assetId;
  QString platformId;
  VehicleTransport transport = VehicleTransport::UdpListener;
  int mavlinkHostPort = 0;
  QString serialDevice;
  int serialBaudRate = 57600;
};

struct PlatformRuntimeHandle {
  QString assetId;
  QString platformId;
  QString containerName;
  QString grpcEndpoint;
  int grpcHostPort = 0;
  int mavlinkHostPort = 0;
  bool hasMavproxySidecar = false;
};

struct PlatformOperationResult {
  bool accepted = false;
  QString message;
  QString details;
  PlatformRuntimeHandle handle;
};

class PlatformRuntimeApi {
public:
  using ProgressCallback = std::function<void(const QString& stage, const QString& detail)>;
  using ResultCallback = std::function<void(PlatformOperationResult)>;

  virtual ~PlatformRuntimeApi() = default;

  virtual QVector<PlatformDefinition> listPlatforms() const = 0;
  virtual QString configurationError() const = 0;
  virtual void preflight(QObject* context, ResultCallback callback) = 0;
  virtual void start(const PlatformStartRequest& request, QObject* context,
                     ProgressCallback progress, ResultCallback callback) = 0;
  virtual void stop(const PlatformRuntimeHandle& handle, QObject* context,
                    ResultCallback callback) = 0;
  virtual void stopAll(QObject* context, ResultCallback callback) = 0;
};

} // namespace e2c::application::platform
