#include "infrastructure/vehicle/QGrpcVehicleCommandApi.h"

#include "drone/drone_service.qpb.h"
#include "drone/drone_service_client.grpc.qpb.h"

#include <QtGrpc/qabstractgrpcchannel.h>
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpcchanneloptions.h>
#include <QtGrpc/qgrpchttp2channel.h>
#include <QtGrpc/qgrpcoperation.h>
#include <QtGrpc/qgrpcstatus.h>
#include <QtGrpc/qgrpcstream.h>
#include <QtCore/QEventLoop>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QUrl>

#include <chrono>
#include <cstdint>
#include <utility>

namespace e2c::infrastructure::vehicle {

namespace {

using application::vehicle::CommandResult;

constexpr auto kConnectTimeout = std::chrono::seconds(3);
constexpr std::int32_t kTelemetryHandshakeRateHz = 2;

CommandResult makeRejectedResult(QString message) {
  return {false, message.toStdString()};
}

CommandResult makeAcceptedResult(QString message) {
  return {true, message.toStdString()};
}

} // namespace

QGrpcVehicleCommandApi::QGrpcVehicleCommandApi() = default;

QGrpcVehicleCommandApi::~QGrpcVehicleCommandApi() = default;

void QGrpcVehicleCommandApi::attachTelemetryStreamHandlers() {
  QObject::connect(telemetryStream_.get(), &QGrpcServerStream::messageReceived,
                   telemetryStream_.get(), [this]() {
                     if (telemetryStream_ == nullptr) {
                       return;
                     }

                     const auto response =
                         telemetryStream_->read<drone::FetchTelemetryStreamResponse>();
                     if (!response.has_value() || !response->success() || !response->hasData()) {
                       return;
                     }

                     latestTelemetry_ = response->data();
                   });

  QObject::connect(telemetryStream_.get(), &QGrpcOperation::finished, telemetryStream_.get(),
                   [this](const QGrpcStatus&) {
                     if (telemetryStream_ == nullptr) {
                       return;
                     }

                     connected_ = false;
                     latestTelemetry_.reset();
                   });
}

CommandResult QGrpcVehicleCommandApi::connect(const std::string& connectionString) {
  const QUrl endpoint = QUrl(QString::fromStdString(connectionString));
  if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port() <= 0) {
    return makeRejectedResult("Enter a valid gRPC endpoint with host and port.");
  }

  disconnect();

  QGrpcChannelOptions channelOptions;

  auto channel = std::make_shared<QGrpcHttp2Channel>(endpoint, channelOptions);
  auto client = std::make_unique<drone::DroneService::Client>();
  if (!client->attachChannel(channel)) {
    return makeRejectedResult("Unable to attach the generated gRPC client to the channel.");
  }

  QGrpcCallOptions callOptions;

  drone::FetchTelemetryStreamRequest request;
  request.setRateHz(kTelemetryHandshakeRateHz);

  auto telemetryStream = client->FetchTelemetryStream(request, callOptions);
  if (telemetryStream == nullptr) {
    return makeRejectedResult("Unable to create the telemetry stream request.");
  }

  CommandResult result =
      makeRejectedResult("The telemetry stream did not return a handshake packet.");
  QEventLoop eventLoop;
  QObject handshakeContext;
  bool handshakeComplete = false;
  QTimer handshakeTimer;
  handshakeTimer.setSingleShot(true);

  QObject::connect(&handshakeTimer, &QTimer::timeout, &handshakeContext, [&]() {
    if (handshakeComplete) {
      return;
    }

    result = makeRejectedResult(
        QString("Telemetry stream handshake timed out for %1.").arg(endpoint.authority()));
    eventLoop.quit();
  });

  QObject::connect(
      telemetryStream.get(), &QGrpcServerStream::messageReceived, &handshakeContext, [&]() {
        handshakeTimer.stop();
        const auto response = telemetryStream->read<drone::FetchTelemetryStreamResponse>();
        if (!response.has_value()) {
          result =
              makeRejectedResult("Received a telemetry event but could not decode the payload.");
          handshakeComplete = true;
          eventLoop.quit();
          return;
        }

        if (response->hasData()) {
          latestTelemetry_ = response->data();
        }

        if (!response->success()) {
          result =
              makeRejectedResult(QString("Telemetry stream rejected the request (result code %1).")
                                     .arg(static_cast<int>(response->resultCode())));
          handshakeComplete = true;
          eventLoop.quit();
          return;
        }

        result = makeAcceptedResult(
            QString("Telemetry stream connected at %1.").arg(endpoint.authority()));
        handshakeComplete = true;
        eventLoop.quit();
      });

  QObject::connect(
      telemetryStream.get(), &QGrpcOperation::finished, &handshakeContext,
      [&](const QGrpcStatus& status) {
        if (handshakeComplete) {
          return;
        }

        if (!status.isOk()) {
          const QString errorMessage =
              status.message().isEmpty()
                  ? QString("Telemetry stream handshake failed for %1.").arg(endpoint.authority())
                  : status.message();
          result = makeRejectedResult(errorMessage);
          handshakeTimer.stop();
          eventLoop.quit();
          return;
        }

        result = makeRejectedResult(
            "The telemetry stream closed before the first telemetry packet arrived.");
        handshakeTimer.stop();
        eventLoop.quit();
      });

  handshakeTimer.start(kConnectTimeout);
  eventLoop.exec();

  if (!result.accepted) {
    return result;
  }

  channel_ = std::move(channel);
  client_ = std::move(client);
  telemetryStream_ = std::move(telemetryStream);
  connectedEndpoint_ = endpoint.toString().toStdString();
  connected_ = true;
  attachTelemetryStreamHandlers();

  return result;
}

void QGrpcVehicleCommandApi::connectAsync(const std::string& connectionString, QObject* context,
                                          ConnectCallback callback) {
  const QUrl endpoint = QUrl(QString::fromStdString(connectionString));
  if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port() <= 0) {
    if (callback) {
      callback(makeRejectedResult("Enter a valid gRPC endpoint with host and port."));
    }
    return;
  }

  disconnect();

  QGrpcChannelOptions channelOptions;
  channel_ = std::make_shared<QGrpcHttp2Channel>(endpoint, channelOptions);
  client_ = std::make_unique<drone::DroneService::Client>();
  if (!client_->attachChannel(channel_)) {
    const auto result =
        makeRejectedResult("Unable to attach the generated gRPC client to the channel.");
    disconnect();
    if (callback) {
      callback(result);
    }
    return;
  }

  QGrpcCallOptions callOptions;

  drone::FetchTelemetryStreamRequest request;
  request.setRateHz(kTelemetryHandshakeRateHz);

  telemetryStream_ = client_->FetchTelemetryStream(request, callOptions);
  if (telemetryStream_ == nullptr) {
    const auto result = makeRejectedResult("Unable to create the telemetry stream request.");
    disconnect();
    if (callback) {
      callback(result);
    }
    return;
  }

  auto* handshakeContext = new QObject(context);
  auto* handshakeTimer = new QTimer(handshakeContext);
  handshakeTimer->setSingleShot(true);
  auto handshakeComplete = std::make_shared<bool>(false);

  auto finishHandshake = [this, endpoint, callback = std::move(callback), handshakeContext,
                          handshakeTimer,
                          handshakeComplete](CommandResult result, bool accepted) mutable {
    if (*handshakeComplete) {
      return;
    }

    *handshakeComplete = true;
    handshakeTimer->stop();
    if (!accepted) {
      disconnect();
    } else {
      connectedEndpoint_ = endpoint.toString().toStdString();
      connected_ = true;
      attachTelemetryStreamHandlers();
    }

    if (callback) {
      callback(result);
    }

    handshakeContext->deleteLater();
  };

  QObject::connect(
      handshakeTimer, &QTimer::timeout, handshakeContext, [finishHandshake, endpoint]() mutable {
        finishHandshake(
            makeRejectedResult(
                QString("Telemetry stream handshake timed out for %1.").arg(endpoint.authority())),
            false);
      });

  QObject::connect(
      telemetryStream_.get(), &QGrpcServerStream::messageReceived, handshakeContext,
      [this, finishHandshake, endpoint]() mutable {
        if (telemetryStream_ == nullptr) {
          finishHandshake(makeRejectedResult("The telemetry stream closed before the handshake."),
                          false);
          return;
        }

        const auto response = telemetryStream_->read<drone::FetchTelemetryStreamResponse>();
        if (!response.has_value()) {
          finishHandshake(
              makeRejectedResult("Received a telemetry event but could not decode the payload."),
              false);
          return;
        }

        if (response->hasData()) {
          latestTelemetry_ = response->data();
        }

        if (!response->success()) {
          finishHandshake(
              makeRejectedResult(QString("Telemetry stream rejected the request (result code %1).")
                                     .arg(static_cast<int>(response->resultCode()))),
              false);
          return;
        }

        finishHandshake(makeAcceptedResult(
                            QString("Telemetry stream connected at %1.").arg(endpoint.authority())),
                        true);
      });

  QObject::connect(
      telemetryStream_.get(), &QGrpcOperation::finished, handshakeContext,
      [finishHandshake, endpoint, handshakeTimer](const QGrpcStatus& status) mutable {
        if (!status.isOk()) {
          const QString errorMessage =
              status.message().isEmpty()
                  ? QString("Telemetry stream handshake failed for %1.").arg(endpoint.authority())
                  : status.message();
          finishHandshake(makeRejectedResult(errorMessage), false);
          return;
        }

        finishHandshake(
            makeRejectedResult(
                "The telemetry stream closed before the first telemetry packet arrived."),
            false);
      });

  handshakeTimer->start(kConnectTimeout);
}

CommandResult QGrpcVehicleCommandApi::disconnect() {
  connected_ = false;
  latestTelemetry_.reset();
  if (telemetryStream_ != nullptr) {
    telemetryStream_->cancel();
    telemetryStream_.reset();
  }
  client_.reset();
  channel_.reset();
  connectedEndpoint_.clear();
  return makeAcceptedResult("Disconnected.");
}

CommandResult QGrpcVehicleCommandApi::arm(bool) {
  return notImplemented("Arm");
}

CommandResult QGrpcVehicleCommandApi::disarm(bool) {
  return notImplemented("Disarm");
}

CommandResult QGrpcVehicleCommandApi::takeoff(double) {
  return notImplemented("Takeoff");
}

CommandResult QGrpcVehicleCommandApi::setLandMode() {
  return notImplemented("Land");
}

CommandResult QGrpcVehicleCommandApi::setReturnMode() {
  return notImplemented("Return");
}

CommandResult QGrpcVehicleCommandApi::setHoldMode() {
  return notImplemented("Hold");
}

CommandResult QGrpcVehicleCommandApi::setMissionMode() {
  return notImplemented("Mission");
}

CommandResult QGrpcVehicleCommandApi::setGuidedMode() {
  return notImplemented("Guided");
}

CommandResult QGrpcVehicleCommandApi::setHome(const domain::navigation::GeoPoint&) {
  return notImplemented("Set home");
}

CommandResult QGrpcVehicleCommandApi::gotoLocation(const domain::navigation::GeoPoint&) {
  return notImplemented("Goto location");
}

CommandResult
QGrpcVehicleCommandApi::uploadMission(const std::vector<domain::mission::MissionItem>&) {
  return notImplemented("Upload mission");
}

CommandResult QGrpcVehicleCommandApi::startMission() {
  return notImplemented("Start mission");
}

CommandResult QGrpcVehicleCommandApi::deleteMission() {
  return notImplemented("Delete mission");
}

bool QGrpcVehicleCommandApi::isConnected() const {
  return connected_;
}

std::optional<application::vehicle::TelemetrySnapshot>
QGrpcVehicleCommandApi::latestTelemetry() const {
  if (!latestTelemetry_.has_value()) {
    return std::nullopt;
  }

  const auto& telemetry = *latestTelemetry_;
  application::vehicle::TelemetrySnapshot snapshot;

  if (telemetry.hasPosition()) {
    const auto& position = telemetry.position();
    snapshot.latitudeDeg = position.latDeg();
    snapshot.longitudeDeg = position.lonDeg();
    snapshot.absoluteAltitudeMeters = position.absAltM();
    snapshot.relativeAltitudeMeters = position.relAltM();
  }

  if (telemetry.hasBattery()) {
    const auto& battery = telemetry.battery();
    snapshot.voltageVolts = battery.voltageV();
    snapshot.remainingPercent = battery.remainingPercent();
  }

  auto parseCounterBytes = [](const QByteArray& bytes) -> int {
    if (bytes.isEmpty()) {
      return 0;
    }

    bool ok = false;
    const int textValue = QString::fromLatin1(bytes).trimmed().toInt(&ok);
    if (ok) {
      return textValue;
    }

    int rawValue = 0;
    for (unsigned char byte : bytes) {
      rawValue = (rawValue << 8) | byte;
    }
    return rawValue;
  };

  if (telemetry.hasGpsInfo()) {
    const auto& gpsInfo = telemetry.gpsInfo();
    snapshot.gpsFixType = parseCounterBytes(gpsInfo.fixType());
    snapshot.satellites = parseCounterBytes(gpsInfo.numSatellites());
    snapshot.hdop = gpsInfo.hdop();
    snapshot.vdop = gpsInfo.vdop();
  }

  if (telemetry.hasAttitude()) {
    const auto& attitude = telemetry.attitude();
    snapshot.rollDeg = attitude.rollDeg();
    snapshot.pitchDeg = attitude.pitchDeg();
    snapshot.yawDeg = attitude.yawDeg();
  }

  if (telemetry.hasHomePosition()) {
    const auto& homePosition = telemetry.homePosition();
    snapshot.homeLatitudeDeg = homePosition.latDeg();
    snapshot.homeLongitudeDeg = homePosition.lonDeg();
    snapshot.homeAltitudeMeters = homePosition.altM();
    snapshot.homeValid = homePosition.valid() != 0;
  }

  if (!telemetry.flightMode().isEmpty()) {
    snapshot.flightMode = telemetry.flightMode().toStdString();
  }
  if (telemetry.timestampMs() != 0) {
    snapshot.timestampMs = telemetry.timestampMs();
  }

  return snapshot;
}

CommandResult QGrpcVehicleCommandApi::notImplemented(const char* actionName) const {
  return makeRejectedResult(QString("%1 is not wired to QgRPC yet.").arg(actionName));
}

} // namespace e2c::infrastructure::vehicle
