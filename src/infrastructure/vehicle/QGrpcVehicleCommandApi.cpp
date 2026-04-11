#include "infrastructure/vehicle/QGrpcVehicleCommandApi.h"

#include "drone/drone_service.qpb.h"
#include "drone/drone_service_client.grpc.qpb.h"
#include "infrastructure/vehicle/RawTelemetryDecoder.h"
#include "infrastructure/vehicle/TelemetryUtils.h"

#include <QtGrpc/qabstractgrpcchannel.h>
#include <QtGrpc/qgrpccallreply.h>
#include <QtGrpc/qgrpccalloptions.h>
#include <QtGrpc/qgrpcchanneloptions.h>
#include <QtGrpc/qgrpchttp2channel.h>
#include <QtGrpc/qgrpcoperation.h>
#include <QtGrpc/qgrpcoperationcontext.h>
#include <QtGrpc/qgrpcstatus.h>
#include <QtGrpc/qgrpcstream.h>
#include <QtCore/QEventLoop>
#include <QtCore/QObject>
#include <QtCore/QPointer>
#include <QtCore/QTimer>
#include <QtCore/QUrl>

#include <chrono>
#include <cmath>
#include <cstdint>
#include <limits>
#include <utility>
#include <variant>

namespace e2c::infrastructure::vehicle {

namespace {

using application::vehicle::CommandResult;

constexpr auto kConnectTimeout = std::chrono::seconds(3);
constexpr auto kUnaryCommandTimeout = std::chrono::seconds(5);
constexpr std::int32_t kTelemetryHandshakeRateHz = 2;
constexpr std::uint32_t kHomePositionValid = 1U;
constexpr std::uint32_t kMissionCurrentTrue = 1U;
constexpr std::uint32_t kMissionAutoContinueTrue = 1U;
constexpr std::uint32_t kMissionFrameGlobalRelativeAlt = 3U;
constexpr std::uint32_t kMissionCommandNavWaypoint = 16U;
constexpr std::uint32_t kMissionTypeStandard = 0U;
constexpr std::size_t kMaxMissionItemCount =
    static_cast<std::size_t>(std::numeric_limits<std::uint16_t>::max()) + 1U;

CommandResult makeRejectedResult(QString message) {
  return {false, message.toStdString()};
}

CommandResult makeAcceptedResult(QString message) {
  return {true, message.toStdString()};
}

CommandResult makeTelemetryDegradedResult(const QUrl& endpoint) {
  return makeAcceptedResult(
      QString("Connected to %1, but the telemetry payload could not be decoded. "
              "Telemetry will stay unavailable until the client and server schemas match.")
          .arg(endpoint.authority()));
}

// `operationContextForStream` relies on a Qt implementation detail: the current
// QtGrpc implementation attaches `QGrpcOperationContext` as a child QObject of
// `QGrpcServerStream`, which lets us probe it via `findChild<QGrpcOperationContext*>()`.
// Returning `nullptr` preserves a safe fallback when that child is absent, and callers
// should treat this as best-effort behavior because future Qt versions may change how
// `QGrpcServerStream` owns or exposes `QGrpcOperationContext`.
QGrpcOperationContext* operationContextForStream(QGrpcServerStream* stream) {
  if (stream == nullptr) {
    return nullptr;
  }

  return stream->findChild<QGrpcOperationContext*>();
}

application::vehicle::TelemetrySnapshot snapshotFromQtTelemetry(const drone::Telemetry& telemetry) {
  application::vehicle::TelemetrySnapshot snapshot;

  if (telemetry.hasPosition()) {
    const auto& position = telemetry.position();
    snapshot.latitudeDeg = position.latDeg();
    snapshot.longitudeDeg = position.lonDeg();
    snapshot.absoluteAltitudeMeters = position.absAltM();
    snapshot.relativeAltitudeMeters = position.relAltM();
    snapshot.headingDeg = position.headingDeg();
  }

  if (telemetry.hasSpeed()) {
    const auto& speed = telemetry.speed();
    snapshot.groundSpeedMetersPerSecond = speed.groundSpeedMs();
    snapshot.airspeedMetersPerSecond = speed.airspeedMs();
    snapshot.xVelocityMetersPerSecond = speed.vxMs();
    snapshot.yVelocityMetersPerSecond = speed.vyMs();
    snapshot.zVelocityMetersPerSecond = speed.vzMs();
  }

  if (telemetry.hasBattery()) {
    const auto& battery = telemetry.battery();
    snapshot.voltageVolts = battery.voltageV();
    snapshot.remainingPercent = battery.remainingPercent();
  }

  if (telemetry.hasGpsInfo()) {
    const auto& gpsInfo = telemetry.gpsInfo();
    if (!gpsInfo.fixType().isEmpty()) {
      if (const auto parsedFixType = parseCounterBytes(gpsInfo.fixType());
          parsedFixType.has_value()) {
        snapshot.gpsFixType = *parsedFixType;
      }
    }
    if (!gpsInfo.numSatellites().isEmpty()) {
      if (const auto parsedSatellites = parseCounterBytes(gpsInfo.numSatellites());
          parsedSatellites.has_value()) {
        snapshot.satellites = *parsedSatellites;
      }
    }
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
  snapshot.armed = telemetry.armed() != 0;
  if (telemetry.timestampMs() != 0) {
    snapshot.timestampMs = telemetry.timestampMs();
  }

  return snapshot;
}

CommandResult makeTimeoutResult(const QString& actionName) {
  return makeRejectedResult(QString("%1 request timed out.").arg(actionName));
}

template <typename Response>
CommandResult makeCommandResult(const QString& actionName, const Response& response) {
  const int resultCode = static_cast<int>(response.resultCode());
  QString message = response.message();
  if (message.isEmpty()) {
    message =
        response.success()
            ? QString("%1 command accepted.").arg(actionName)
            : QString("%1 command was rejected (result code %2).").arg(actionName).arg(resultCode);
  } else if (!response.success() && resultCode != 0 &&
             !message.contains(QStringLiteral("result code"), Qt::CaseInsensitive)) {
    message = QString("%1 (result code %2)").arg(message).arg(resultCode);
  }

  return {response.success(), message.toStdString()};
}

template <typename Request, typename Response, typename Invoker>
CommandResult invokeUnaryCommand(drone::DroneService::Client* client, bool connected,
                                 const QString& actionName, const Request& request,
                                 Invoker&& invoker) {
  if (!connected || client == nullptr) {
    return makeRejectedResult("Connect to a vehicle before sending commands.");
  }

  auto reply = invoker(*client, request);
  if (reply == nullptr) {
    return makeRejectedResult(QString("%1 request could not be created.").arg(actionName));
  }

  CommandResult result =
      makeRejectedResult(QString("%1 request did not complete.").arg(actionName));
  QEventLoop eventLoop;
  QObject completionContext;
  bool completed = false;
  QTimer timeoutTimer;
  timeoutTimer.setSingleShot(true);

  QObject::connect(&timeoutTimer, &QTimer::timeout, &completionContext, [&]() {
    if (completed) {
      return;
    }

    completed = true;
    reply->cancel();
    result = makeTimeoutResult(actionName);
    eventLoop.quit();
  });

  QObject::connect(
      reply.get(), &QGrpcOperation::finished, &completionContext, [&](const QGrpcStatus& status) {
        if (completed) {
          return;
        }

        completed = true;
        timeoutTimer.stop();
        if (!status.isOk()) {
          const QString errorMessage = status.message().isEmpty()
                                           ? QString("%1 request failed.").arg(actionName)
                                           : status.message();
          result = makeRejectedResult(errorMessage);
          eventLoop.quit();
          return;
        }

        const auto response = reply->template read<Response>();
        if (!response.has_value()) {
          result = makeRejectedResult(QString("%1 response could not be decoded.").arg(actionName));
          eventLoop.quit();
          return;
        }

        result = makeCommandResult(actionName, *response);
        eventLoop.quit();
      });

  timeoutTimer.start(kUnaryCommandTimeout);
  eventLoop.exec();
  return result;
}

template <typename Request, typename Response, typename Invoker>
void invokeUnaryCommandAsync(drone::DroneService::Client* client, bool connected,
                             const QString& actionName, const Request& request, QObject* context,
                             application::vehicle::CommandCallback callback, Invoker&& invoker) {
  if (!connected || client == nullptr) {
    if (callback) {
      callback(makeRejectedResult("Connect to a vehicle before sending commands."));
    }
    return;
  }

  auto reply = invoker(*client, request);
  if (reply == nullptr) {
    if (callback) {
      callback(makeRejectedResult(QString("%1 request could not be created.").arg(actionName)));
    }
    return;
  }

  auto* operationContext = new QObject(context);
  auto* timeoutTimer = new QTimer(operationContext);
  timeoutTimer->setSingleShot(true);
  auto* replyPtr = reply.release();
  replyPtr->setParent(operationContext);
  auto completed = std::make_shared<bool>(false);

  auto finish = [operationContext, timeoutTimer, completed,
                 callback = std::move(callback)](CommandResult result) mutable {
    if (*completed) {
      return;
    }

    *completed = true;
    timeoutTimer->stop();
    operationContext->deleteLater();
    if (callback) {
      try {
        callback(std::move(result));
      } catch (...) {
        throw;
      }
    }
  };

  QObject::connect(timeoutTimer, &QTimer::timeout, operationContext,
                   [replyPtr, actionName, finish]() mutable {
                     replyPtr->cancel();
                     finish(makeTimeoutResult(actionName));
                   });

  QObject::connect(
      replyPtr, &QGrpcOperation::finished, operationContext,
      [replyPtr, actionName, finish](const QGrpcStatus& status) mutable {
        if (!status.isOk()) {
          const QString errorMessage = status.message().isEmpty()
                                           ? QString("%1 request failed.").arg(actionName)
                                           : status.message();
          finish(makeRejectedResult(errorMessage));
          return;
        }

        const auto response = replyPtr->template read<Response>();
        if (!response.has_value()) {
          finish(makeRejectedResult(QString("%1 response could not be decoded.").arg(actionName)));
          return;
        }

        finish(makeCommandResult(actionName, *response));
      });

  timeoutTimer->start(kUnaryCommandTimeout);
}

bool isValidLatitude(double latitude) {
  return std::isfinite(latitude) && latitude >= -90.0 && latitude <= 90.0;
}

bool isValidLongitude(double longitude) {
  return std::isfinite(longitude) && longitude >= -180.0 && longitude <= 180.0;
}

using MissionItemConversionResult = std::variant<drone::MissionItem, QString>;

QString missionItemCountError(std::size_t missionItemCount) {
  if (missionItemCount > kMaxMissionItemCount) {
    return QString("Mission exceeds MAVLink sequence limit of %1 items.")
        .arg(static_cast<qulonglong>(kMaxMissionItemCount));
  }

  return {};
}

MissionItemConversionResult toRpcMissionItem(const domain::mission::MissionItem& missionItem,
                                             std::uint16_t expectedSequence) {
  if (missionItem.sequence != expectedSequence) {
    return QString("sequence mismatch; expected %1 but received %2")
        .arg(static_cast<qulonglong>(expectedSequence))
        .arg(static_cast<qulonglong>(missionItem.sequence));
  }

  if (missionItem.latitudeDegE7 < -900000000 || missionItem.latitudeDegE7 > 900000000) {
    return QString("invalid latitude %1 degE7").arg(missionItem.latitudeDegE7);
  }

  if (missionItem.longitudeDegE7 < -1800000000 || missionItem.longitudeDegE7 > 1800000000) {
    return QString("invalid longitude %1 degE7").arg(missionItem.longitudeDegE7);
  }

  if (!std::isfinite(missionItem.param1)) {
    return QString("non-finite param1");
  }

  if (!std::isfinite(missionItem.param2)) {
    return QString("non-finite param2");
  }

  if (!std::isfinite(missionItem.param3)) {
    return QString("non-finite param3");
  }

  if (!std::isfinite(missionItem.param4)) {
    return QString("non-finite param4");
  }

  if (!std::isfinite(missionItem.altitudeMeters)) {
    return QString("invalid altitude");
  }

  drone::MissionItem rpcMissionItem;
  rpcMissionItem.setSeq(static_cast<std::uint32_t>(missionItem.sequence));
  rpcMissionItem.setFrame(missionItem.frame);
  rpcMissionItem.setCommand(missionItem.command);
  rpcMissionItem.setCurrent(expectedSequence == 0 ? 1U : 0U);
  rpcMissionItem.setAutocontinue(missionItem.autoContinue ? 1U : 0U);
  rpcMissionItem.setParam1(missionItem.param1);
  rpcMissionItem.setParam2(missionItem.param2);
  rpcMissionItem.setParam3(missionItem.param3);
  rpcMissionItem.setParam4(missionItem.param4);
  rpcMissionItem.setX(missionItem.latitudeDegE7);
  rpcMissionItem.setY(missionItem.longitudeDegE7);
  rpcMissionItem.setZ(missionItem.altitudeMeters);
  rpcMissionItem.setMissionType(missionItem.missionType);
  return rpcMissionItem;
}

} // namespace

QGrpcVehicleCommandApi::QGrpcVehicleCommandApi() = default;

QGrpcVehicleCommandApi::~QGrpcVehicleCommandApi() {
  disconnect();
  lifetimeGuard_.reset();
}

void QGrpcVehicleCommandApi::clearPendingHandshake() {
  if (pendingHandshakeTimer_ != nullptr) {
    pendingHandshakeTimer_->stop();
    pendingHandshakeTimer_.clear();
  }

  if (pendingHandshakeContext_ != nullptr) {
    pendingHandshakeContext_->deleteLater();
    pendingHandshakeContext_.clear();
  }
}

void QGrpcVehicleCommandApi::attachTelemetryStreamHandlers() {
  if (auto* operationContext = operationContextForStream(telemetryStream_.get());
      operationContext != nullptr) {
    QObject::connect(operationContext, &QGrpcOperationContext::messageReceived,
                     telemetryStream_.get(), [this](const QByteArray& payload) {
                       const auto response = decodeTelemetryStreamResponse(payload);
                       if (!response.has_value()) {
                         return;
                       }

                       if (response->success.has_value() && !*response->success) {
                         return;
                       }

                       if (response->telemetry.has_value()) {
                         latestTelemetry_ = response->telemetry;
                       }
                     });
  } else {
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

                       latestTelemetry_ = snapshotFromQtTelemetry(response->data());
                     });
  }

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

  if (auto* operationContext = operationContextForStream(telemetryStream.get());
      operationContext != nullptr) {
    QObject::connect(operationContext, &QGrpcOperationContext::messageReceived, &handshakeContext,
                     [&](const QByteArray& payload) {
                       handshakeTimer.stop();
                       const auto response = decodeTelemetryStreamResponse(payload);
                       if (!response.has_value()) {
                         result = makeTelemetryDegradedResult(endpoint);
                         handshakeComplete = true;
                         eventLoop.quit();
                         return;
                       }

                       if (response->success.has_value() && !*response->success) {
                         result = makeRejectedResult(
                             QString("Telemetry stream rejected the request (result code %1).")
                                 .arg(response->resultCode.value_or(0)));
                         handshakeComplete = true;
                         eventLoop.quit();
                         return;
                       }

                       if (response->telemetry.has_value()) {
                         latestTelemetry_ = response->telemetry;
                       }

                       result = makeAcceptedResult(
                           QString("Telemetry stream connected at %1.").arg(endpoint.authority()));
                       handshakeComplete = true;
                       eventLoop.quit();
                     });
  } else {
    QObject::connect(
        telemetryStream.get(), &QGrpcServerStream::messageReceived, &handshakeContext, [&]() {
          handshakeTimer.stop();
          const auto response = telemetryStream->read<drone::FetchTelemetryStreamResponse>();
          if (!response.has_value()) {
            result = makeTelemetryDegradedResult(endpoint);
            handshakeComplete = true;
            eventLoop.quit();
            return;
          }

          if (!response->success()) {
            result = makeRejectedResult(
                QString("Telemetry stream rejected the request (result code %1).")
                    .arg(static_cast<int>(response->resultCode())));
            handshakeComplete = true;
            eventLoop.quit();
            return;
          }

          if (response->hasData()) {
            latestTelemetry_ = snapshotFromQtTelemetry(response->data());
          }

          result = makeAcceptedResult(
              QString("Telemetry stream connected at %1.").arg(endpoint.authority()));
          handshakeComplete = true;
          eventLoop.quit();
        });
  }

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

  ++connectAttemptId_;
  disconnect();
  const std::uint64_t attemptId = connectAttemptId_;
  const std::weak_ptr<int> lifetimeGuard = lifetimeGuard_;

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
  QPointer<QObject> callbackContext(context);
  const bool hadContext = (context != nullptr);
  clearPendingHandshake();
  pendingHandshakeContext_ = handshakeContext;
  pendingHandshakeTimer_ = handshakeTimer;
  const QPointer<QGrpcServerStream> localStream(telemetryStream_.get());

  auto finishHandshake = [this, endpoint, callback = std::move(callback), handshakeContext,
                          handshakeTimer, callbackContext, hadContext, attemptId, handshakeComplete,
                          lifetimeGuard](CommandResult result, bool accepted) mutable {
    if (lifetimeGuard.expired()) {
      return;
    }

    if (attemptId != connectAttemptId_) {
      return;
    }

    if (*handshakeComplete) {
      return;
    }

    *handshakeComplete = true;
    handshakeTimer->stop();
    if (pendingHandshakeTimer_ == handshakeTimer) {
      pendingHandshakeTimer_.clear();
    }
    if (pendingHandshakeContext_ == handshakeContext) {
      pendingHandshakeContext_.clear();
    }
    if (!accepted) {
      // Intentionally clear only connected_, latestTelemetry_, and connectedEndpoint_ here;
      // channel_, client_, and telemetryStream_ stay intact to avoid re-entrancy or teardown
      // ordering issues while RPC work may still be unwinding. Full cleanup is deferred to
      // disconnect(), which runs on the next connection attempt or other guarded operations.
      connected_ = false;
      latestTelemetry_.reset();
      connectedEndpoint_.clear();
    } else {
      connectedEndpoint_ = endpoint.toString().toStdString();
      connected_ = true;
      attachTelemetryStreamHandlers();
    }

    handshakeContext->deleteLater();

    if (callback) {
      if (callbackContext != nullptr) {
        QTimer::singleShot(0, callbackContext,
                           [callback = std::move(callback), result = std::move(result)]() mutable {
                             callback(std::move(result));
                           });
      } else if (!hadContext) {
        callback(std::move(result));
      }
    }
  };

  QObject::connect(
      handshakeTimer, &QTimer::timeout, handshakeContext, [finishHandshake, endpoint]() mutable {
        finishHandshake(
            makeRejectedResult(
                QString("Telemetry stream handshake timed out for %1.").arg(endpoint.authority())),
            false);
      });

  if (auto* operationContext = operationContextForStream(telemetryStream_.get());
      operationContext != nullptr) {
    QObject::connect(
        operationContext, &QGrpcOperationContext::messageReceived, handshakeContext,
        [this, finishHandshake, endpoint, attemptId, lifetimeGuard,
         localStream](const QByteArray& payload) mutable {
          if (lifetimeGuard.expired()) {
            return;
          }

          if (attemptId != connectAttemptId_) {
            return;
          }

          if (localStream == nullptr || telemetryStream_.get() != localStream.data()) {
            finishHandshake(makeRejectedResult("The telemetry stream closed before the handshake."),
                            false);
            return;
          }

          const auto response = decodeTelemetryStreamResponse(payload);
          if (!response.has_value()) {
            finishHandshake(makeTelemetryDegradedResult(endpoint), true);
            return;
          }

          if (response->success.has_value() && !*response->success) {
            finishHandshake(makeRejectedResult(
                                QString("Telemetry stream rejected the request (result code %1).")
                                    .arg(response->resultCode.value_or(0))),
                            false);
            return;
          }

          if (response->telemetry.has_value()) {
            latestTelemetry_ = response->telemetry;
          }

          finishHandshake(
              makeAcceptedResult(
                  QString("Telemetry stream connected at %1.").arg(endpoint.authority())),
              true);
        });
  } else {
    QObject::connect(
        telemetryStream_.get(), &QGrpcServerStream::messageReceived, handshakeContext,
        [this, finishHandshake, endpoint, attemptId, lifetimeGuard, localStream]() mutable {
          if (lifetimeGuard.expired()) {
            return;
          }

          if (attemptId != connectAttemptId_) {
            return;
          }

          if (localStream == nullptr || telemetryStream_.get() != localStream.data()) {
            finishHandshake(makeRejectedResult("The telemetry stream closed before the handshake."),
                            false);
            return;
          }

          const auto response = localStream->read<drone::FetchTelemetryStreamResponse>();
          if (!response.has_value()) {
            finishHandshake(makeTelemetryDegradedResult(endpoint), true);
            return;
          }

          if (!response->success()) {
            finishHandshake(makeRejectedResult(
                                QString("Telemetry stream rejected the request (result code %1).")
                                    .arg(static_cast<int>(response->resultCode()))),
                            false);
            return;
          }

          if (response->hasData()) {
            latestTelemetry_ = snapshotFromQtTelemetry(response->data());
          }

          finishHandshake(
              makeAcceptedResult(
                  QString("Telemetry stream connected at %1.").arg(endpoint.authority())),
              true);
        });
  }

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
  ++connectAttemptId_;
  clearPendingHandshake();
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

CommandResult QGrpcVehicleCommandApi::arm(bool force) {
  drone::ArmRequest request;
  request.setForce(force ? 1U : 0U);

  return invokeUnaryCommand<drone::ArmRequest, drone::ArmResponse>(
      client_.get(), connected_, "Arm", request,
      [](drone::DroneService::Client& client, const drone::ArmRequest& rpcRequest) {
        return client.Arm(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::armAsync(bool force, QObject* context, CommandCallback callback) {
  drone::ArmRequest request;
  request.setForce(force ? 1U : 0U);

  invokeUnaryCommandAsync<drone::ArmRequest, drone::ArmResponse>(
      client_.get(), connected_, "Arm", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::ArmRequest& rpcRequest) {
        return client.Arm(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::disarm(bool force) {
  drone::DisarmRequest request;
  request.setForce(force ? 1U : 0U);

  return invokeUnaryCommand<drone::DisarmRequest, drone::DisarmResponse>(
      client_.get(), connected_, "Disarm", request,
      [](drone::DroneService::Client& client, const drone::DisarmRequest& rpcRequest) {
        return client.Disarm(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::disarmAsync(bool force, QObject* context, CommandCallback callback) {
  drone::DisarmRequest request;
  request.setForce(force ? 1U : 0U);

  invokeUnaryCommandAsync<drone::DisarmRequest, drone::DisarmResponse>(
      client_.get(), connected_, "Disarm", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::DisarmRequest& rpcRequest) {
        return client.Disarm(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::takeoff(double altitudeMeters) {
  if (!std::isfinite(altitudeMeters) || altitudeMeters <= 0.0) {
    return makeRejectedResult("Enter a takeoff altitude greater than zero.");
  }

  drone::TakeoffRequest request;
  request.setAltitude(static_cast<float>(altitudeMeters));

  return invokeUnaryCommand<drone::TakeoffRequest, drone::TakeoffResponse>(
      client_.get(), connected_, "Takeoff", request,
      [](drone::DroneService::Client& client, const drone::TakeoffRequest& rpcRequest) {
        return client.Takeoff(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::takeoffAsync(double altitudeMeters, QObject* context,
                                          CommandCallback callback) {
  if (!std::isfinite(altitudeMeters) || altitudeMeters <= 0.0) {
    if (callback) {
      callback(makeRejectedResult("Enter a takeoff altitude greater than zero."));
    }
    return;
  }

  drone::TakeoffRequest request;
  request.setAltitude(static_cast<float>(altitudeMeters));

  invokeUnaryCommandAsync<drone::TakeoffRequest, drone::TakeoffResponse>(
      client_.get(), connected_, "Takeoff", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::TakeoffRequest& rpcRequest) {
        return client.Takeoff(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setLandMode() {
  drone::LandRequest request;
  return invokeUnaryCommand<drone::LandRequest, drone::LandResponse>(
      client_.get(), connected_, "Land", request,
      [](drone::DroneService::Client& client, const drone::LandRequest& rpcRequest) {
        return client.Land(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setLandModeAsync(QObject* context, CommandCallback callback) {
  drone::LandRequest request;
  invokeUnaryCommandAsync<drone::LandRequest, drone::LandResponse>(
      client_.get(), connected_, "Land", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::LandRequest& rpcRequest) {
        return client.Land(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setReturnMode() {
  drone::ReturnRequest request;
  return invokeUnaryCommand<drone::ReturnRequest, drone::ReturnResponse>(
      client_.get(), connected_, "Return", request,
      [](drone::DroneService::Client& client, const drone::ReturnRequest& rpcRequest) {
        return client.Return(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setReturnModeAsync(QObject* context, CommandCallback callback) {
  drone::ReturnRequest request;
  invokeUnaryCommandAsync<drone::ReturnRequest, drone::ReturnResponse>(
      client_.get(), connected_, "Return", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::ReturnRequest& rpcRequest) {
        return client.Return(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setHoldMode() {
  drone::HoldRequest request;
  return invokeUnaryCommand<drone::HoldRequest, drone::HoldResponse>(
      client_.get(), connected_, "Hold", request,
      [](drone::DroneService::Client& client, const drone::HoldRequest& rpcRequest) {
        return client.Hold(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setHoldModeAsync(QObject* context, CommandCallback callback) {
  drone::HoldRequest request;
  invokeUnaryCommandAsync<drone::HoldRequest, drone::HoldResponse>(
      client_.get(), connected_, "Hold", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::HoldRequest& rpcRequest) {
        return client.Hold(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setMissionMode() {
  return startMission();
}

void QGrpcVehicleCommandApi::setMissionModeAsync(QObject* context, CommandCallback callback) {
  startMissionAsync(context, std::move(callback));
}

CommandResult QGrpcVehicleCommandApi::setGuidedMode() {
  return notImplemented("Guided mode");
}

CommandResult QGrpcVehicleCommandApi::setHome(const domain::navigation::GeoPoint& homePosition) {
  if (!isValidLatitude(homePosition.latitude) || !isValidLongitude(homePosition.longitude) ||
      !std::isfinite(homePosition.altitudeMeters)) {
    return makeRejectedResult("Enter a valid home position before sending the command.");
  }

  drone::HomePosition mslPosition;
  mslPosition.setLatDeg(static_cast<float>(homePosition.latitude));
  mslPosition.setLonDeg(static_cast<float>(homePosition.longitude));
  mslPosition.setAltM(static_cast<float>(homePosition.altitudeMeters));
  mslPosition.setValid(kHomePositionValid);

  drone::SetHomeRequest request;
  request.setMslPosition(std::move(mslPosition));

  return invokeUnaryCommand<drone::SetHomeRequest, drone::SetHomeResponse>(
      client_.get(), connected_, "Set home", request,
      [](drone::DroneService::Client& client, const drone::SetHomeRequest& rpcRequest) {
        return client.SetHome(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setHomeAsync(const domain::navigation::GeoPoint& homePosition,
                                          QObject* context, CommandCallback callback) {
  if (!isValidLatitude(homePosition.latitude) || !isValidLongitude(homePosition.longitude) ||
      !std::isfinite(homePosition.altitudeMeters)) {
    if (callback) {
      callback(makeRejectedResult("Enter a valid home position before sending the command."));
    }
    return;
  }

  drone::HomePosition mslPosition;
  mslPosition.setLatDeg(static_cast<float>(homePosition.latitude));
  mslPosition.setLonDeg(static_cast<float>(homePosition.longitude));
  mslPosition.setAltM(static_cast<float>(homePosition.altitudeMeters));
  mslPosition.setValid(kHomePositionValid);

  drone::SetHomeRequest request;
  request.setMslPosition(std::move(mslPosition));

  invokeUnaryCommandAsync<drone::SetHomeRequest, drone::SetHomeResponse>(
      client_.get(), connected_, "Set home", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::SetHomeRequest& rpcRequest) {
        return client.SetHome(rpcRequest);
      });
}

CommandResult
QGrpcVehicleCommandApi::gotoLocation(const domain::navigation::GeoPoint& targetLocation) {
  if (!isValidLatitude(targetLocation.latitude) || !isValidLongitude(targetLocation.longitude) ||
      !std::isfinite(targetLocation.altitudeMeters)) {
    return makeRejectedResult("Enter a valid target location before sending the command.");
  }

  drone::MissionItem item;
  item.setSeq(0U);
  item.setFrame(kMissionFrameGlobalRelativeAlt);
  item.setCommand(kMissionCommandNavWaypoint);
  item.setCurrent(kMissionCurrentTrue);
  item.setAutocontinue(kMissionAutoContinueTrue);
  item.setParam1(0.0F);
  item.setParam2(0.0F);
  item.setParam3(0.0F);
  item.setParam4(0.0F);
  item.setX(static_cast<std::int32_t>(std::llround(targetLocation.latitude * 1e7)));
  item.setY(static_cast<std::int32_t>(std::llround(targetLocation.longitude * 1e7)));
  item.setZ(static_cast<float>(targetLocation.altitudeMeters));
  item.setMissionType(kMissionTypeStandard);

  drone::GotoLocationRequest request;
  request.setItem(std::move(item));

  return invokeUnaryCommand<drone::GotoLocationRequest, drone::GotoLocationResponse>(
      client_.get(), connected_, "Goto location", request,
      [](drone::DroneService::Client& client, const drone::GotoLocationRequest& rpcRequest) {
        return client.GotoLocation(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::gotoLocationAsync(const domain::navigation::GeoPoint& targetLocation,
                                               QObject* context, CommandCallback callback) {
  if (!isValidLatitude(targetLocation.latitude) || !isValidLongitude(targetLocation.longitude) ||
      !std::isfinite(targetLocation.altitudeMeters)) {
    if (callback) {
      callback(makeRejectedResult("Enter a valid target location before sending the command."));
    }
    return;
  }

  drone::MissionItem item;
  item.setSeq(0U);
  item.setFrame(kMissionFrameGlobalRelativeAlt);
  item.setCommand(kMissionCommandNavWaypoint);
  item.setCurrent(kMissionCurrentTrue);
  item.setAutocontinue(kMissionAutoContinueTrue);
  item.setParam1(0.0F);
  item.setParam2(0.0F);
  item.setParam3(0.0F);
  item.setParam4(0.0F);
  item.setX(static_cast<std::int32_t>(std::llround(targetLocation.latitude * 1e7)));
  item.setY(static_cast<std::int32_t>(std::llround(targetLocation.longitude * 1e7)));
  item.setZ(static_cast<float>(targetLocation.altitudeMeters));
  item.setMissionType(kMissionTypeStandard);

  drone::GotoLocationRequest request;
  request.setItem(std::move(item));

  invokeUnaryCommandAsync<drone::GotoLocationRequest, drone::GotoLocationResponse>(
      client_.get(), connected_, "Goto location", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::GotoLocationRequest& rpcRequest) {
        return client.GotoLocation(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::uploadMission(
    const std::vector<domain::mission::MissionItem>& missionItems) {
  if (missionItems.empty()) {
    return makeRejectedResult("Add at least one mission item before uploading.");
  }
  if (const auto countError = missionItemCountError(missionItems.size()); !countError.isEmpty()) {
    return makeRejectedResult(countError);
  }

  QList<drone::MissionItem> rpcMissionItems;
  rpcMissionItems.reserve(static_cast<qsizetype>(missionItems.size()));

  for (std::size_t index = 0; index < missionItems.size(); ++index) {
    const auto rpcMissionItem =
        toRpcMissionItem(missionItems.at(index), static_cast<std::uint16_t>(index));
    if (std::holds_alternative<QString>(rpcMissionItem)) {
      return makeRejectedResult(QString("Mission item %1 is invalid: %2")
                                    .arg(static_cast<qulonglong>(index))
                                    .arg(std::get<QString>(rpcMissionItem)));
    }

    rpcMissionItems.push_back(std::get<drone::MissionItem>(rpcMissionItem));
  }

  drone::UploadMissionRequest request;
  request.setMissionItems(std::move(rpcMissionItems));

  return invokeUnaryCommand<drone::UploadMissionRequest, drone::UploadMissionResponse>(
      client_.get(), connected_, "Upload mission", request,
      [](drone::DroneService::Client& client, const drone::UploadMissionRequest& rpcRequest) {
        return client.UploadMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::uploadMissionAsync(
    const std::vector<domain::mission::MissionItem>& missionItems, QObject* context,
    CommandCallback callback) {
  if (missionItems.empty()) {
    if (callback) {
      callback(makeRejectedResult("Add at least one mission item before uploading."));
    }
    return;
  }
  if (const auto countError = missionItemCountError(missionItems.size()); !countError.isEmpty()) {
    if (callback) {
      callback(makeRejectedResult(countError));
    }
    return;
  }

  QList<drone::MissionItem> rpcMissionItems;
  rpcMissionItems.reserve(static_cast<qsizetype>(missionItems.size()));

  for (std::size_t index = 0; index < missionItems.size(); ++index) {
    const auto rpcMissionItem =
        toRpcMissionItem(missionItems.at(index), static_cast<std::uint16_t>(index));
    if (std::holds_alternative<QString>(rpcMissionItem)) {
      if (callback) {
        callback(makeRejectedResult(QString("Mission item %1 is invalid: %2")
                                        .arg(static_cast<qulonglong>(index))
                                        .arg(std::get<QString>(rpcMissionItem))));
      }
      return;
    }

    rpcMissionItems.push_back(std::get<drone::MissionItem>(rpcMissionItem));
  }

  drone::UploadMissionRequest request;
  request.setMissionItems(std::move(rpcMissionItems));

  invokeUnaryCommandAsync<drone::UploadMissionRequest, drone::UploadMissionResponse>(
      client_.get(), connected_, "Upload mission", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::UploadMissionRequest& rpcRequest) {
        return client.UploadMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::startMission() {
  drone::StartMissionRequest request;
  return invokeUnaryCommand<drone::StartMissionRequest, drone::StartMissionResponse>(
      client_.get(), connected_, "Start mission", request,
      [](drone::DroneService::Client& client, const drone::StartMissionRequest& rpcRequest) {
        return client.StartMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::startMissionAsync(QObject* context, CommandCallback callback) {
  drone::StartMissionRequest request;
  invokeUnaryCommandAsync<drone::StartMissionRequest, drone::StartMissionResponse>(
      client_.get(), connected_, "Start mission", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::StartMissionRequest& rpcRequest) {
        return client.StartMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::pauseMission() {
  drone::PauseMissionRequest request;
  return invokeUnaryCommand<drone::PauseMissionRequest, drone::PauseMissionResponse>(
      client_.get(), connected_, "Pause mission", request,
      [](drone::DroneService::Client& client, const drone::PauseMissionRequest& rpcRequest) {
        return client.PauseMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::pauseMissionAsync(QObject* context, CommandCallback callback) {
  drone::PauseMissionRequest request;
  invokeUnaryCommandAsync<drone::PauseMissionRequest, drone::PauseMissionResponse>(
      client_.get(), connected_, "Pause mission", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::PauseMissionRequest& rpcRequest) {
        return client.PauseMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::resumeMission() {
  drone::ResumeMissionRequest request;
  return invokeUnaryCommand<drone::ResumeMissionRequest, drone::ResumeMissionResponse>(
      client_.get(), connected_, "Resume mission", request,
      [](drone::DroneService::Client& client, const drone::ResumeMissionRequest& rpcRequest) {
        return client.ResumeMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::resumeMissionAsync(QObject* context, CommandCallback callback) {
  drone::ResumeMissionRequest request;
  invokeUnaryCommandAsync<drone::ResumeMissionRequest, drone::ResumeMissionResponse>(
      client_.get(), connected_, "Resume mission", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::ResumeMissionRequest& rpcRequest) {
        return client.ResumeMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::deleteMission() {
  drone::DeleteMissionRequest request;
  return invokeUnaryCommand<drone::DeleteMissionRequest, drone::DeleteMissionResponse>(
      client_.get(), connected_, "Delete mission", request,
      [](drone::DroneService::Client& client, const drone::DeleteMissionRequest& rpcRequest) {
        return client.DeleteMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::deleteMissionAsync(QObject* context, CommandCallback callback) {
  drone::DeleteMissionRequest request;
  invokeUnaryCommandAsync<drone::DeleteMissionRequest, drone::DeleteMissionResponse>(
      client_.get(), connected_, "Delete mission", request, context, std::move(callback),
      [](drone::DroneService::Client& client, const drone::DeleteMissionRequest& rpcRequest) {
        return client.DeleteMission(rpcRequest);
      });
}

bool QGrpcVehicleCommandApi::isConnected() const {
  return connected_;
}

std::optional<application::vehicle::TelemetrySnapshot>
QGrpcVehicleCommandApi::latestTelemetry() const {
  return latestTelemetry_;
}

CommandResult QGrpcVehicleCommandApi::notImplemented(const char* actionName) const {
  return makeRejectedResult(QString("%1 is not wired to QgRPC yet.").arg(actionName));
}

} // namespace e2c::infrastructure::vehicle
