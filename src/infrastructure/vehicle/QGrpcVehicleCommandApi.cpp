#include "infrastructure/vehicle/QGrpcVehicleCommandApi.h"

#include "application/vehicle/VehicleCommandSupport.h"
#include "command.grpc.pb.h"
#include "e2c/gcs/asset/uav/common/command_client.grpc.qpb.h"
#include "infrastructure/vehicle/RawTelemetryDecoder.h"
#include "infrastructure/vehicle/TelemetryUtils.h"
#include "usv/command.grpc.pb.h"

#include <QtCore/QMetaObject>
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

#include <grpcpp/create_channel.h>
#include <grpcpp/impl/client_unary_call.h>
#include <grpcpp/impl/rpc_method.h>
#include <grpcpp/security/credentials.h>
#include <grpcpp/support/sync_stream.h>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cmath>
#include <cstdint>
#include <limits>
#include <mutex>
#include <string>
#include <thread>
#include <utility>
#include <variant>
#include <vector>

namespace e2c::infrastructure::vehicle {

struct NativeGrpcState {
  std::shared_ptr<grpc::Channel> channel;
  std::unique_ptr<grpc::ClientContext> telemetryContext;
  std::thread telemetryThread;
  std::mutex telemetryContextMutex;
  std::mutex telemetryStartupMutex;
  std::condition_variable telemetryStartupCv;
  bool telemetryStartupResolved = false;
  bool telemetryStartupAccepted = false;
  bool telemetryStartupHasTelemetry = false;
  QString telemetryStartupError;
  std::mutex telemetryMutex;
  std::optional<application::vehicle::TelemetrySnapshot> latestTelemetry;
  std::atomic<bool> connected = false;
  std::atomic<bool> stopRequested = false;
};

namespace {

using application::vehicle::CommandResult;
namespace native_uav = ::e2c::nativegrpc::asset::uav::common;
namespace native_usv = ::e2c::nativegrpc::asset::usv::common;

constexpr auto kConnectTimeout = std::chrono::seconds(6);
constexpr auto kUnaryCommandTimeout = std::chrono::seconds(5);
constexpr std::int32_t kTelemetryHandshakeRateHz = 2;
constexpr std::uint32_t kHomePositionValid = 1U;
constexpr std::uint32_t kMissionCurrentTrue = 1U;
constexpr std::uint32_t kMissionAutoContinueTrue = 1U;
constexpr std::uint32_t kMissionFrameGlobalRelativeAlt = 3U;
constexpr std::uint32_t kMissionCommandNavWaypoint = 16U;
constexpr std::uint32_t kMissionTypeStandard = 0U;
constexpr std::size_t kMaxMissionItemCount =
    static_cast<std::size_t>(std::numeric_limits<std::uint16_t>::max());
constexpr char kUavArmMethod[] = "/e2c.gcs.asset.uav.common.UavService/Arm";
constexpr char kUavDisarmMethod[] = "/e2c.gcs.asset.uav.common.UavService/Disarm";
constexpr char kUavTakeoffMethod[] = "/e2c.gcs.asset.uav.common.UavService/Takeoff";
constexpr char kUavLandMethod[] = "/e2c.gcs.asset.uav.common.UavService/Land";
constexpr char kUavReturnMethod[] = "/e2c.gcs.asset.uav.common.UavService/Return";
constexpr char kUavHoldMethod[] = "/e2c.gcs.asset.uav.common.UavService/Hold";
constexpr char kUavSetHomeMethod[] = "/e2c.gcs.asset.uav.common.UavService/SetHome";
constexpr char kUavGotoLocationMethod[] = "/e2c.gcs.asset.uav.common.UavService/GotoLocation";
constexpr char kUavUploadMissionMethod[] = "/e2c.gcs.asset.uav.common.UavService/UploadMission";
constexpr char kUavStartMissionMethod[] = "/e2c.gcs.asset.uav.common.UavService/StartMission";
constexpr char kUavDeleteMissionMethod[] = "/e2c.gcs.asset.uav.common.UavService/DeleteMission";
constexpr char kUavPauseMissionMethod[] = "/e2c.gcs.asset.uav.common.UavService/PauseMission";
constexpr char kUavResumeMissionMethod[] = "/e2c.gcs.asset.uav.common.UavService/ResumeMission";
constexpr char kUavFetchTelemetryStreamMethod[] =
    "/e2c.gcs.asset.uav.common.UavService/FetchTelemetryStream";
constexpr char kNativeUavFetchTelemetryStreamMethod[] =
    "/e2c.nativegrpc.asset.uav.common.UavService/FetchTelemetryStream";
constexpr char kUsvArmMethod[] = "/e2c.gcs.asset.usv.common.UsvService/Arm";
constexpr char kUsvDisarmMethod[] = "/e2c.gcs.asset.usv.common.UsvService/Disarm";
constexpr char kUsvReturnMethod[] = "/e2c.gcs.asset.usv.common.UsvService/Return";
constexpr char kUsvHoldMethod[] = "/e2c.gcs.asset.usv.common.UsvService/Hold";
constexpr char kUsvSetHomeMethod[] = "/e2c.gcs.asset.usv.common.UsvService/SetHome";
constexpr char kUsvGotoLocationMethod[] = "/e2c.gcs.asset.usv.common.UsvService/GotoLocation";
constexpr char kUsvUploadMissionMethod[] = "/e2c.gcs.asset.usv.common.UsvService/UploadMission";
constexpr char kUsvStartMissionMethod[] = "/e2c.gcs.asset.usv.common.UsvService/StartMission";
constexpr char kUsvDeleteMissionMethod[] = "/e2c.gcs.asset.usv.common.UsvService/DeleteMission";
constexpr char kUsvPauseMissionMethod[] = "/e2c.gcs.asset.usv.common.UsvService/PauseMission";
constexpr char kUsvResumeMissionMethod[] = "/e2c.gcs.asset.usv.common.UsvService/ResumeMission";
constexpr char kUsvFetchTelemetryStreamMethod[] =
    "/e2c.gcs.asset.usv.common.UsvService/FetchTelemetryStream";
constexpr char kNativeUsvFetchTelemetryStreamMethod[] =
    "/e2c.nativegrpc.asset.usv.common.UsvService/FetchTelemetryStream";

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

CommandResult makePendingTelemetryResult(const QUrl& endpoint) {
  return makeAcceptedResult(
      QString("Telemetry stream connected at %1. Awaiting the first telemetry packet.")
          .arg(endpoint.authority()));
}

// QtGrpc exposes raw stream frames through QGrpcOperationContext before the
// generated message decoder runs. Some remote servers use telemetry payload
// encodings that the generated Qt classes reject, so we keep a best-effort
// path to decode the wire payload ourselves when that context is available.
QGrpcOperationContext* operationContextForStream(QGrpcServerStream* stream) {
  if (stream == nullptr) {
    return nullptr;
  }

  return stream->findChild<QGrpcOperationContext*>();
}

bool shouldUseNativeGrpcBackend(const QUrl& endpoint) {
  const QString host = endpoint.host().trimmed().toLower();
  // Prefer the native client for all supported endpoints for now. In
  // particular, loopback asset services can reject the generated Qt telemetry
  // handshake even when the command channel is otherwise healthy, which keeps
  // the asset from being added to the roster.
  Q_UNUSED(host);
  return true;
}

bool isUsvAssetType(const QString& assetTypeId) {
  return assetTypeId.trimmed().compare(QStringLiteral("usv"), Qt::CaseInsensitive) == 0;
}

std::string nativeGrpcFallbackMethodName(const char* methodName) {
  std::string fallback(methodName);
  const std::string declaredPackage = "/e2c.gcs.";
  const std::string generatedPackage = "/e2c.nativegrpc.";
  const auto packagePosition = fallback.find(declaredPackage);
  if (packagePosition != std::string::npos) {
    fallback.replace(packagePosition, declaredPackage.size(), generatedPackage);
  }
  return fallback;
}

std::string legacyUavServiceFallbackMethodName(const std::string& methodName) {
  std::string fallback(methodName);
  const std::string modernService = ".UavService/";
  const std::string legacyService = ".DroneService/";
  const auto servicePosition = fallback.find(modernService);
  if (servicePosition != std::string::npos) {
    fallback.replace(servicePosition, modernService.size(), legacyService);
  }
  return fallback;
}

std::vector<std::string> grpcMethodNameCandidates(const char* methodName) {
  std::vector<std::string> candidates;
  auto addUniqueCandidate = [&candidates](std::string candidate) {
    if (std::find(candidates.cbegin(), candidates.cend(), candidate) == candidates.cend()) {
      candidates.push_back(std::move(candidate));
    }
  };

  addUniqueCandidate(methodName);

  const std::string legacyServiceFallback = legacyUavServiceFallbackMethodName(methodName);
  addUniqueCandidate(legacyServiceFallback);

  const std::string nativePackageFallback = nativeGrpcFallbackMethodName(methodName);
  addUniqueCandidate(nativePackageFallback);
  addUniqueCandidate(legacyUavServiceFallbackMethodName(nativePackageFallback));

  return candidates;
}

application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const native_uav::Telemetry& telemetry) {
  application::vehicle::TelemetrySnapshot snapshot;
  snapshot.receivedAt = std::chrono::steady_clock::now();

  if (telemetry.has_position()) {
    const auto& position = telemetry.position();
    snapshot.latitudeDeg = position.lat_deg();
    snapshot.longitudeDeg = position.lon_deg();
    snapshot.absoluteAltitudeMeters = position.abs_alt_m();
    snapshot.relativeAltitudeMeters = position.rel_alt_m();
    snapshot.headingDeg = position.heading_deg();
  }

  if (telemetry.has_speed()) {
    const auto& speed = telemetry.speed();
    snapshot.groundSpeedMetersPerSecond = speed.ground_speed_ms();
    snapshot.airspeedMetersPerSecond = speed.airspeed_ms();
    snapshot.xVelocityMetersPerSecond = speed.vx_ms();
    snapshot.yVelocityMetersPerSecond = speed.vy_ms();
    snapshot.zVelocityMetersPerSecond = speed.vz_ms();
  }

  if (telemetry.has_battery()) {
    const auto& battery = telemetry.battery();
    snapshot.voltageVolts = battery.voltage_v();
    snapshot.remainingPercent = battery.remaining_percent();
  }

  if (telemetry.has_gps_info()) {
    const auto& gpsInfo = telemetry.gps_info();
    if (gpsInfo.fix_type() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.gpsFixType = static_cast<int>(gpsInfo.fix_type());
    }
    if (gpsInfo.num_satellites() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.satellites = static_cast<int>(gpsInfo.num_satellites());
    }
    snapshot.hdop = gpsInfo.hdop();
    snapshot.vdop = gpsInfo.vdop();
  }

  if (telemetry.has_attitude()) {
    const auto& attitude = telemetry.attitude();
    snapshot.rollDeg = attitude.roll_deg();
    snapshot.pitchDeg = attitude.pitch_deg();
    snapshot.yawDeg = attitude.yaw_deg();
  }

  if (telemetry.has_home_position()) {
    const auto& homePosition = telemetry.home_position();
    snapshot.homeLatitudeDeg = homePosition.lat_deg();
    snapshot.homeLongitudeDeg = homePosition.lon_deg();
    snapshot.homeAltitudeMeters = homePosition.alt_m();
    snapshot.homeValid = homePosition.valid() != 0;
  }

  if (telemetry.has_status_message()) {
    const auto& statusMessage = telemetry.status_message();
    if (statusMessage.severity() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.statusSeverity = static_cast<int>(statusMessage.severity());
    }
    if (!statusMessage.message().empty()) {
      snapshot.statusMessage = statusMessage.message();
    }
  }

  if (telemetry.has_link_status()) {
    const auto& linkStatus = telemetry.link_status();
    snapshot.linkConnected = linkStatus.is_connected() != 0;
    if (linkStatus.rssi_value() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkRssi = static_cast<int>(linkStatus.rssi_value());
    }
    if (linkStatus.latency_ms() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkLatencyMs = static_cast<int>(linkStatus.latency_ms());
    }
  }

  if (!telemetry.asset_mode().empty()) {
    snapshot.flightMode = telemetry.asset_mode();
  }
  snapshot.armed = telemetry.armed() != 0;
  if (telemetry.timestamp_ms() != 0) {
    snapshot.timestampMs = telemetry.timestamp_ms();
  }

  return snapshot;
}

application::vehicle::TelemetrySnapshot
snapshotFromNativeTelemetry(const native_usv::Telemetry& telemetry) {
  application::vehicle::TelemetrySnapshot snapshot;
  snapshot.receivedAt = std::chrono::steady_clock::now();

  if (telemetry.has_position()) {
    const auto& position = telemetry.position();
    snapshot.latitudeDeg = position.lat_deg();
    snapshot.longitudeDeg = position.lon_deg();
    snapshot.absoluteAltitudeMeters = position.abs_alt_m();
    snapshot.relativeAltitudeMeters = position.depth_m();
    snapshot.headingDeg = position.heading_deg();
  }

  if (telemetry.has_speed()) {
    const auto& speed = telemetry.speed();
    snapshot.groundSpeedMetersPerSecond = speed.ground_speed_ms();
    snapshot.airspeedMetersPerSecond = speed.water_speed_ms();
    snapshot.xVelocityMetersPerSecond = speed.vx_ms();
    snapshot.yVelocityMetersPerSecond = speed.vy_ms();
    snapshot.zVelocityMetersPerSecond = speed.vz_ms();
  }

  if (telemetry.has_battery()) {
    const auto& battery = telemetry.battery();
    snapshot.voltageVolts = battery.voltage_v();
    snapshot.remainingPercent = battery.remaining_percent();
  }

  if (telemetry.has_gps_info()) {
    const auto& gpsInfo = telemetry.gps_info();
    if (gpsInfo.fix_type() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.gpsFixType = static_cast<int>(gpsInfo.fix_type());
    }
    if (gpsInfo.num_satellites() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.satellites = static_cast<int>(gpsInfo.num_satellites());
    }
    snapshot.hdop = gpsInfo.hdop();
    snapshot.vdop = gpsInfo.vdop();
  }

  if (telemetry.has_attitude()) {
    const auto& attitude = telemetry.attitude();
    snapshot.rollDeg = attitude.roll_deg();
    snapshot.pitchDeg = attitude.pitch_deg();
    snapshot.yawDeg = attitude.yaw_deg();
  }

  if (telemetry.has_home_position()) {
    const auto& homePosition = telemetry.home_position();
    snapshot.homeLatitudeDeg = homePosition.lat_deg();
    snapshot.homeLongitudeDeg = homePosition.lon_deg();
    snapshot.homeAltitudeMeters = homePosition.alt_m();
    snapshot.homeValid = homePosition.valid() != 0;
  }

  if (telemetry.has_status_message()) {
    const auto& statusMessage = telemetry.status_message();
    if (statusMessage.severity() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.statusSeverity = static_cast<int>(statusMessage.severity());
    }
    if (!statusMessage.message().empty()) {
      snapshot.statusMessage = statusMessage.message();
    }
  }

  if (telemetry.has_link_status()) {
    const auto& linkStatus = telemetry.link_status();
    snapshot.linkConnected = linkStatus.is_connected() != 0;
    if (linkStatus.rssi_value() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkRssi = static_cast<int>(linkStatus.rssi_value());
    }
    if (linkStatus.latency_ms() <= static_cast<std::uint32_t>(std::numeric_limits<int>::max())) {
      snapshot.linkLatencyMs = static_cast<int>(linkStatus.latency_ms());
    }
  }

  if (!telemetry.asset_mode().empty()) {
    snapshot.flightMode = telemetry.asset_mode();
  }
  snapshot.armed = telemetry.armed() != 0;
  if (telemetry.timestamp_ms() != 0) {
    snapshot.timestampMs = telemetry.timestamp_ms();
  }

  return snapshot;
}

template <typename Response>
CommandResult makeNativeCommandResult(const QString& actionName, const Response& response) {
  QString message = QString::fromStdString(response.message());
  const int resultCode = response.result_code();
  // `success` is the authoritative acceptance flag; result_code is supplementary
  // detail (it defaults to 0, so it must never on its own promote a rejection to
  // accepted — that would report a refused arm/takeoff as successful).
  const bool accepted = response.success();
  if (message.isEmpty()) {
    message =
        accepted
            ? QString("%1 command accepted.").arg(actionName)
            : QString("%1 command was rejected (result code %2).").arg(actionName).arg(resultCode);
  } else if (!accepted && resultCode != 0 &&
             !message.contains(QStringLiteral("result code"), Qt::CaseInsensitive)) {
    message = QString("%1 (result code %2)").arg(message).arg(resultCode);
  }

  return {accepted, message.toStdString()};
}

CommandResult makeGrpcStatusRejectedResult(const grpc::Status& status, const QString& fallback) {
  if (status.ok()) {
    return makeAcceptedResult(fallback);
  }

  const QString message = QString::fromStdString(status.error_message()).trimmed().isEmpty()
                              ? fallback
                              : QString::fromStdString(status.error_message());
  return makeRejectedResult(message);
}

void resolveNativeTelemetryStartup(NativeGrpcState& state, bool accepted, bool hasTelemetry,
                                   QString error = {}) {
  {
    std::lock_guard<std::mutex> lock(state.telemetryStartupMutex);
    if (state.telemetryStartupResolved) {
      return;
    }

    state.telemetryStartupResolved = true;
    state.telemetryStartupAccepted = accepted;
    state.telemetryStartupHasTelemetry = hasTelemetry;
    state.telemetryStartupError = std::move(error);
  }
  state.telemetryStartupCv.notify_all();
}

CommandResult waitForNativeTelemetryStartup(NativeGrpcState& state, const QUrl& endpoint) {
  std::unique_lock<std::mutex> lock(state.telemetryStartupMutex);
  const bool resolved = state.telemetryStartupCv.wait_for(
      lock, kConnectTimeout, [&state]() { return state.telemetryStartupResolved; });

  if (!resolved) {
    return makePendingTelemetryResult(endpoint);
  }

  if (state.telemetryStartupAccepted) {
    if (state.telemetryStartupHasTelemetry) {
      return makeAcceptedResult(
          QString("Telemetry stream connected at %1.").arg(endpoint.authority()));
    }
    return makePendingTelemetryResult(endpoint);
  }

  return makeRejectedResult(
      state.telemetryStartupError.isEmpty()
          ? QString("Telemetry stream handshake failed for %1.").arg(endpoint.authority())
          : state.telemetryStartupError);
}

template <typename Callback>
void postCommandResult(QObject* context, bool hadContext, std::weak_ptr<int> lifetimeGuard,
                       Callback callback, CommandResult result) {
  if (!callback || lifetimeGuard.expired()) {
    return;
  }

  QPointer<QObject> callbackContext(context);
  if (callbackContext != nullptr) {
    QMetaObject::invokeMethod(
        callbackContext,
        [callback = std::move(callback), result = std::move(result), lifetimeGuard]() mutable {
          if (lifetimeGuard.expired()) {
            return;
          }
          callback(std::move(result));
        },
        Qt::QueuedConnection);
  } else if (!hadContext) {
    callback(std::move(result));
  }
}

application::vehicle::TelemetrySnapshot snapshotFromQtTelemetry(const drone::Telemetry& telemetry) {
  application::vehicle::TelemetrySnapshot snapshot;
  snapshot.receivedAt = std::chrono::steady_clock::now();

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
    if (gpsInfo.fixType() <= static_cast<QtProtobuf::uint32>(std::numeric_limits<int>::max())) {
      snapshot.gpsFixType = static_cast<int>(gpsInfo.fixType());
    }
    if (gpsInfo.numSatellites() <=
        static_cast<QtProtobuf::uint32>(std::numeric_limits<int>::max())) {
      snapshot.satellites = static_cast<int>(gpsInfo.numSatellites());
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

  if (!telemetry.assetMode().isEmpty()) {
    snapshot.flightMode = telemetry.assetMode().toStdString();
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
  // `success` is the authoritative acceptance flag; result_code is supplementary
  // detail (it defaults to 0, so it must never on its own promote a rejection to
  // accepted — that would report a refused arm/takeoff as successful).
  const bool accepted = response.success();
  QString message = response.message();
  if (message.isEmpty()) {
    message =
        accepted
            ? QString("%1 command accepted.").arg(actionName)
            : QString("%1 command was rejected (result code %2).").arg(actionName).arg(resultCode);
  } else if (!accepted && resultCode != 0 &&
             !message.contains(QStringLiteral("result code"), Qt::CaseInsensitive)) {
    message = QString("%1 (result code %2)").arg(message).arg(resultCode);
  }

  return {accepted, message.toStdString()};
}

template <typename Request, typename Response, typename Invoker>
CommandResult invokeUnaryCommand(drone::UavService::Client* client, bool connected,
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
void invokeUnaryCommandAsync(drone::UavService::Client* client, bool connected,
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
      callback(std::move(result));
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

using NativeUavMissionItemConversionResult = std::variant<native_uav::MissionItem, QString>;

NativeUavMissionItemConversionResult
toNativeUavRpcMissionItem(const domain::mission::MissionItem& missionItem,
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

  if (!std::isfinite(missionItem.param1) || !std::isfinite(missionItem.param2) ||
      !std::isfinite(missionItem.param3) || !std::isfinite(missionItem.param4) ||
      !std::isfinite(missionItem.altitudeMeters)) {
    return QString("mission item contains a non-finite value");
  }

  native_uav::MissionItem rpcMissionItem;
  rpcMissionItem.set_seq(static_cast<std::uint32_t>(missionItem.sequence));
  rpcMissionItem.set_frame(missionItem.frame);
  rpcMissionItem.set_command(missionItem.command);
  rpcMissionItem.set_current(expectedSequence == 0 ? 1U : 0U);
  rpcMissionItem.set_autocontinue(missionItem.autoContinue ? 1U : 0U);
  rpcMissionItem.set_param1(missionItem.param1);
  rpcMissionItem.set_param2(missionItem.param2);
  rpcMissionItem.set_param3(missionItem.param3);
  rpcMissionItem.set_param4(missionItem.param4);
  rpcMissionItem.set_x(missionItem.latitudeDegE7);
  rpcMissionItem.set_y(missionItem.longitudeDegE7);
  rpcMissionItem.set_z(missionItem.altitudeMeters);
  rpcMissionItem.set_mission_type(missionItem.missionType);
  return rpcMissionItem;
}

using NativeUsvMissionItemConversionResult = std::variant<native_usv::MissionItem, QString>;

NativeUsvMissionItemConversionResult
toNativeUsvRpcMissionItem(const domain::mission::MissionItem& missionItem,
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

  if (!std::isfinite(missionItem.param1) || !std::isfinite(missionItem.param2) ||
      !std::isfinite(missionItem.param3) || !std::isfinite(missionItem.param4) ||
      !std::isfinite(missionItem.altitudeMeters)) {
    return QString("mission item contains a non-finite value");
  }

  native_usv::MissionItem rpcMissionItem;
  rpcMissionItem.set_seq(static_cast<std::uint32_t>(missionItem.sequence));
  rpcMissionItem.set_frame(missionItem.frame);
  rpcMissionItem.set_command(missionItem.command);
  rpcMissionItem.set_current(expectedSequence == 0 ? 1U : 0U);
  rpcMissionItem.set_autocontinue(missionItem.autoContinue ? 1U : 0U);
  rpcMissionItem.set_param1(missionItem.param1);
  rpcMissionItem.set_param2(missionItem.param2);
  rpcMissionItem.set_param3(missionItem.param3);
  rpcMissionItem.set_param4(missionItem.param4);
  rpcMissionItem.set_x(missionItem.latitudeDegE7);
  rpcMissionItem.set_y(missionItem.longitudeDegE7);
  rpcMissionItem.set_z(missionItem.altitudeMeters);
  rpcMissionItem.set_mission_type(missionItem.missionType);
  return rpcMissionItem;
}

void stopNativeTelemetryStream(NativeGrpcState& state) {
  state.stopRequested = true;
  state.connected = false;
  {
    std::lock_guard<std::mutex> lock(state.telemetryContextMutex);
    if (state.telemetryContext != nullptr) {
      state.telemetryContext->TryCancel();
    }
  }
  if (state.telemetryThread.joinable()) {
    state.telemetryThread.join();
  }
  {
    std::lock_guard<std::mutex> lock(state.telemetryContextMutex);
    state.telemetryContext.reset();
  }
}

template <typename Request, typename Response, typename SnapshotBuilder>
void startNativeTelemetryStream(NativeGrpcState& state,
                                std::vector<std::string> methodNameCandidates,
                                SnapshotBuilder&& snapshotBuilder) {
  stopNativeTelemetryStream(state);
  {
    std::lock_guard<std::mutex> lock(state.telemetryStartupMutex);
    state.telemetryStartupResolved = false;
    state.telemetryStartupAccepted = false;
    state.telemetryStartupHasTelemetry = false;
    state.telemetryStartupError.clear();
  }
  state.stopRequested = false;
  state.connected = true;
  state.telemetryThread =
      std::thread([&state, methodNameCandidates = std::move(methodNameCandidates),
                   snapshotBuilder = std::forward<SnapshotBuilder>(snapshotBuilder)]() mutable {
        std::size_t methodNameIndex = 0;
        std::optional<grpc::Status> mostInformativeFailure;
        while (!state.stopRequested && methodNameIndex < methodNameCandidates.size()) {
          const std::string& methodName = methodNameCandidates[methodNameIndex];
          auto context = std::make_unique<grpc::ClientContext>();
          grpc::ClientContext* contextPtr = context.get();
          {
            std::lock_guard<std::mutex> lock(state.telemetryContextMutex);
            state.telemetryContext = std::move(context);
          }

          Request request;
          request.set_rate_hz(kTelemetryHandshakeRateHz);
          const grpc::internal::RpcMethod method(methodName.c_str(),
                                                 grpc::internal::RpcMethod::SERVER_STREAMING);
          auto reader = grpc::internal::ClientReaderFactory<Response>::Create(
              state.channel.get(), method, contextPtr, request);
          Response response;
          bool receivedResponse = false;
          while (!state.stopRequested && reader != nullptr && reader->Read(&response)) {
            receivedResponse = true;
            const auto startupState = telemetryStreamStartupState(
                response.success(), response.has_data(), response.result_code());
            if (startupState == TelemetryStreamStartupState::Rejected) {
              resolveNativeTelemetryStartup(
                  state, false, false,
                  QString("Telemetry stream rejected the request (result code %1).")
                      .arg(response.result_code()));
              break;
            }

            if (startupState == TelemetryStreamStartupState::PendingFirstTelemetry) {
              resolveNativeTelemetryStartup(state, true, false);
              continue;
            }

            const auto snapshot = snapshotBuilder(response.data());
            std::lock_guard<std::mutex> lock(state.telemetryMutex);
            state.latestTelemetry = snapshot;
            resolveNativeTelemetryStartup(state, true, true);
          }

          grpc::Status status;
          if (reader != nullptr) {
            status = reader->Finish();
          }

          {
            std::lock_guard<std::mutex> lock(state.telemetryContextMutex);
            if (state.telemetryContext.get() == contextPtr) {
              state.telemetryContext.reset();
            }
          }

          if (state.stopRequested) {
            break;
          }

          // A response proves this method name is served, so its outcome is final. A
          // failure before any response may be specific to this name or transient, so
          // keep probing the remaining names (see shouldTryNextTelemetryMethodCandidate)
          // and report the most informative failure once all of them are exhausted.
          if (!receivedResponse && !status.ok() &&
              shouldTryNextTelemetryMethodCandidate(status.error_code())) {
            if (!mostInformativeFailure.has_value() ||
                isMoreInformativeTelemetryHandshakeFailure(status.error_code(),
                                                           mostInformativeFailure->error_code())) {
              mostInformativeFailure = status;
            }
            ++methodNameIndex;
            if (methodNameIndex < methodNameCandidates.size()) {
              continue;
            }
            status = *mostInformativeFailure;
          }

          if (!status.ok()) {
            const QString message =
                QString::fromStdString(status.error_message()).trimmed().isEmpty()
                    ? QString("Telemetry stream handshake failed.")
                    : QString::fromStdString(status.error_message());
            resolveNativeTelemetryStartup(state, false, false, message);
          } else {
            resolveNativeTelemetryStartup(
                state, false, false,
                QString("The telemetry stream closed before the first telemetry packet arrived."));
          }

          // Keep the command channel usable if telemetry stops; unary commands
          // report their own gRPC status and do not depend on stream lifetime.
          break;
        }
      });
}

template <typename Request, typename Response>
CommandResult invokeNativeUnaryCommand(NativeGrpcState* nativeGrpc, const QString& actionName,
                                       const char* methodName, const Request& request) {
  if (nativeGrpc == nullptr || !nativeGrpc->connected || nativeGrpc->channel == nullptr) {
    return makeRejectedResult("Connect to a vehicle before sending commands.");
  }

  grpc::Status status;
  for (const auto& methodCandidate : grpcMethodNameCandidates(methodName)) {
    grpc::ClientContext context;
    context.set_deadline(std::chrono::system_clock::now() + kUnaryCommandTimeout);
    Response response;
    const grpc::internal::RpcMethod method(methodCandidate.c_str(),
                                           grpc::internal::RpcMethod::NORMAL_RPC);
    status = grpc::internal::BlockingUnaryCall(nativeGrpc->channel.get(), method, &context, request,
                                               &response);
    if (status.ok()) {
      return makeNativeCommandResult(actionName, response);
    }

    if (status.error_code() != grpc::StatusCode::UNIMPLEMENTED) {
      return makeGrpcStatusRejectedResult(status, QString("%1 request failed.").arg(actionName));
    }
  }

  return makeGrpcStatusRejectedResult(status, QString("%1 request failed.").arg(actionName));
}

} // namespace

QGrpcVehicleCommandApi::QGrpcVehicleCommandApi(QString assetTypeId)
    : assetTypeId_(std::move(assetTypeId)) {}

QGrpcVehicleCommandApi::~QGrpcVehicleCommandApi() {
  // Wait for any in-flight async workers to finish before tearing down: their
  // `work()` lambdas dereference `this` (and nativeGrpc_), so the object must
  // outlive them. disconnect() runs afterwards so a connect worker that just
  // re-established nativeGrpc_ is still cleaned up (its telemetry thread joined).
  {
    std::unique_lock<std::mutex> lock(asyncWorkersMutex_);
    asyncWorkersCv_.wait(lock, [this]() { return activeAsyncWorkers_ == 0; });
  }
  disconnect();
  lifetimeGuard_.reset();
}

std::shared_ptr<NativeGrpcState> QGrpcVehicleCommandApi::activeNativeState() const {
  std::lock_guard<std::mutex> lock(stateMutex_);
  if (backend_ != Backend::Native) {
    return nullptr;
  }
  return nativeGrpc_;
}

template <typename Work>
void QGrpcVehicleCommandApi::invokeNativeAsync(QObject* context, std::weak_ptr<int> lifetimeGuard,
                                               application::vehicle::CommandCallback callback,
                                               Work&& work) {
  const bool hadContext = (context != nullptr);
  {
    std::lock_guard<std::mutex> lock(asyncWorkersMutex_);
    ++activeAsyncWorkers_;
  }
  std::thread([this, context, hadContext, lifetimeGuard = std::move(lifetimeGuard),
               callback = std::move(callback), work = std::forward<Work>(work)]() mutable {
    auto result = work();
    postCommandResult(context, hadContext, lifetimeGuard, std::move(callback), std::move(result));
    {
      std::lock_guard<std::mutex> lock(asyncWorkersMutex_);
      --activeAsyncWorkers_;
      asyncWorkersCv_.notify_all();
    }
  }).detach();
}

bool QGrpcVehicleCommandApi::usesUsvProto() const {
  return isUsvAssetType(assetTypeId_);
}

bool QGrpcVehicleCommandApi::usesSupportedProto() const {
  return application::vehicle::hasVehicleCommandBackend(assetTypeId_);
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

CommandResult QGrpcVehicleCommandApi::connectWithNativeGrpc(const std::string& connectionString) {
  const QUrl endpoint = QUrl(QString::fromStdString(connectionString));
  if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port() <= 0) {
    return makeRejectedResult("Enter a valid gRPC endpoint with host and port.");
  }

  auto nativeGrpc = std::make_unique<NativeGrpcState>();
  const auto target = nativeGrpcTargetForEndpoint(endpoint).toStdString();
  nativeGrpc->channel = grpc::CreateChannel(target, grpc::InsecureChannelCredentials());
  if (nativeGrpc->channel == nullptr) {
    return makeRejectedResult("Unable to create the native gRPC client.");
  }

  nativeGrpc->channel->GetState(true);
  if (!nativeGrpc->channel->WaitForConnected(std::chrono::system_clock::now() + kConnectTimeout)) {
    return makeRejectedResult(
        QString("Telemetry stream handshake timed out for %1.").arg(endpoint.authority()));
  }

  {
    std::lock_guard<std::mutex> lock(nativeGrpc->telemetryMutex);
    nativeGrpc->latestTelemetry.reset();
  }

  if (usesUsvProto()) {
    const auto snapshotBuilder = [](const native_usv::Telemetry& telemetry) {
      return snapshotFromNativeTelemetry(telemetry);
    };
    startNativeTelemetryStream<native_usv::FetchTelemetryStreamRequest,
                               native_usv::FetchTelemetryStreamResponse>(
        *nativeGrpc, grpcMethodNameCandidates(kUsvFetchTelemetryStreamMethod), snapshotBuilder);
  } else {
    const auto snapshotBuilder = [](const native_uav::Telemetry& telemetry) {
      return snapshotFromNativeTelemetry(telemetry);
    };
    startNativeTelemetryStream<native_uav::FetchTelemetryStreamRequest,
                               native_uav::FetchTelemetryStreamResponse>(
        *nativeGrpc, grpcMethodNameCandidates(kUavFetchTelemetryStreamMethod), snapshotBuilder);
  }

  const auto startupResult = waitForNativeTelemetryStartup(*nativeGrpc, endpoint);
  if (!startupResult.accepted) {
    stopNativeTelemetryStream(*nativeGrpc);
    return startupResult;
  }

  std::optional<application::vehicle::TelemetrySnapshot> initialTelemetry;
  {
    std::lock_guard<std::mutex> lock(nativeGrpc->telemetryMutex);
    initialTelemetry = nativeGrpc->latestTelemetry;
  }
  // Publish the whole connection state atomically so a concurrent getter never
  // observes backend_==Native with a half-assigned nativeGrpc_.
  {
    std::lock_guard<std::mutex> lock(stateMutex_);
    latestTelemetry_ = std::move(initialTelemetry);
    nativeGrpc_ = std::move(nativeGrpc);
    backend_ = Backend::Native;
    connected_ = true;
    connectedEndpoint_ = endpoint.toString().toStdString();
  }
  return startupResult;
}

void QGrpcVehicleCommandApi::connectWithNativeGrpcAsync(const std::string& connectionString,
                                                        QObject* context,
                                                        ConnectCallback callback) {
  invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                    [this, connectionString]() { return connectWithNativeGrpc(connectionString); });
}

void QGrpcVehicleCommandApi::attachTelemetryStreamHandlers() {
  if (auto* operationContext = operationContextForStream(telemetryStream_.get());
      operationContext != nullptr) {
    QObject::connect(operationContext, &QGrpcOperationContext::messageReceived,
                     telemetryStream_.get(), [this](const QByteArray& payload) {
                       if (telemetryStream_ == nullptr) {
                         return;
                       }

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
  if (!usesSupportedProto()) {
    return makeRejectedResult(
        QString("No gRPC proto is configured for asset type '%1'.").arg(assetTypeId_));
  }

  const QUrl endpoint = QUrl(QString::fromStdString(connectionString));
  if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port() <= 0) {
    return makeRejectedResult("Enter a valid gRPC endpoint with host and port.");
  }

  disconnect();

  if (usesUsvProto() || shouldUseNativeGrpcBackend(endpoint)) {
    return connectWithNativeGrpc(connectionString);
  }

  QGrpcChannelOptions channelOptions;

  auto channel = std::make_shared<QGrpcHttp2Channel>(endpoint, channelOptions);
  auto client = std::make_unique<drone::UavService::Client>();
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

    handshakeComplete = true;
    result =
        telemetryStream->isFinished()
            ? makeRejectedResult(
                  QString("Telemetry stream handshake timed out for %1.").arg(endpoint.authority()))
            : makePendingTelemetryResult(endpoint);
    eventLoop.quit();
  });

  // Note: serverInitialMetadataReceived is intentionally NOT treated as a
  // successful handshake. Initial metadata is a transport-level signal; the
  // server can still reject the stream at the application layer afterwards.
  // Acceptance is decided by the first decoded message (which validates
  // `success`), a finished/error callback, or the timeout below.

  if (auto* operationContext = operationContextForStream(telemetryStream.get());
      operationContext != nullptr) {
    QObject::connect(operationContext, &QGrpcOperationContext::messageReceived, &handshakeContext,
                     [&](const QByteArray& payload) {
                       if (handshakeComplete) {
                         return;
                       }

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
          if (handshakeComplete) {
            return;
          }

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
  backend_ = Backend::Qt;
  connected_ = true;
  attachTelemetryStreamHandlers();

  return result;
}

void QGrpcVehicleCommandApi::connectAsync(const std::string& connectionString, QObject* context,
                                          ConnectCallback callback) {
  if (!usesSupportedProto()) {
    if (callback) {
      callback(makeRejectedResult(
          QString("No gRPC proto is configured for asset type '%1'.").arg(assetTypeId_)));
    }
    return;
  }

  const QUrl endpoint = QUrl(QString::fromStdString(connectionString));
  if (!endpoint.isValid() || endpoint.host().isEmpty() || endpoint.port() <= 0) {
    if (callback) {
      callback(makeRejectedResult("Enter a valid gRPC endpoint with host and port."));
    }
    return;
  }

  if (usesUsvProto() || shouldUseNativeGrpcBackend(endpoint)) {
    ++connectAttemptId_;
    disconnect();
    connectWithNativeGrpcAsync(connectionString, context, std::move(callback));
    return;
  }

  ++connectAttemptId_;
  disconnect();
  const std::uint64_t attemptId = connectAttemptId_;
  const std::weak_ptr<int> lifetimeGuard = lifetimeGuard_;

  QGrpcChannelOptions channelOptions;
  channel_ = std::make_shared<QGrpcHttp2Channel>(endpoint, channelOptions);
  client_ = std::make_unique<drone::UavService::Client>();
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
      backend_ = Backend::Qt;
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
      handshakeTimer, &QTimer::timeout, handshakeContext,
      [this, finishHandshake, endpoint]() mutable {
        finishHandshake(
            telemetryStream_.get() != nullptr && !telemetryStream_->isFinished()
                ? makePendingTelemetryResult(endpoint)
                : makeRejectedResult(QString("Telemetry stream handshake timed out for %1.")
                                         .arg(endpoint.authority())),
            telemetryStream_.get() != nullptr && !telemetryStream_->isFinished());
      });

  // Note: serverInitialMetadataReceived is intentionally NOT treated as an
  // accepted handshake. Initial metadata is transport-level only; the server may
  // still reject the stream at the application layer. Acceptance is driven by the
  // first decoded message (which validates `success`), the finished/error
  // callback, or the timeout above.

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

  // Detach the native state under the lock; stop its telemetry thread outside
  // the lock (the join can block) and let any worker still holding a strong
  // reference keep the state alive until its RPC returns.
  std::shared_ptr<NativeGrpcState> native;
  {
    std::lock_guard<std::mutex> lock(stateMutex_);
    native = std::move(nativeGrpc_);
    connected_ = false;
    latestTelemetry_.reset();
    connectedEndpoint_.clear();
    backend_ = Backend::None;
  }
  if (native != nullptr) {
    stopNativeTelemetryStream(*native);
  }

  if (telemetryStream_ != nullptr) {
    telemetryStream_->cancel();
    telemetryStream_.reset();
  }
  client_.reset();
  channel_.reset();
  return makeAcceptedResult("Disconnected.");
}

CommandResult QGrpcVehicleCommandApi::arm(bool force) {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::ArmRequest request;
      request.set_force(force ? 1U : 0U);
      return invokeNativeUnaryCommand<native_usv::ArmRequest, native_usv::ArmResponse>(
          native.get(), "Arm", kUsvArmMethod, request);
    }

    native_uav::ArmRequest request;
    request.set_force(force ? 1U : 0U);
    return invokeNativeUnaryCommand<native_uav::ArmRequest, native_uav::ArmResponse>(
        native.get(), "Arm", kUavArmMethod, request);
  }

  drone::ArmRequest request;
  request.setForce(force ? 1U : 0U);

  return invokeUnaryCommand<drone::ArmRequest, drone::ArmResponse>(
      client_.get(), connected_, "Arm", request,
      [](drone::UavService::Client& client, const drone::ArmRequest& rpcRequest) {
        return client.Arm(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::armAsync(bool force, QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, force]() { return arm(force); });
    return;
  }

  drone::ArmRequest request;
  request.setForce(force ? 1U : 0U);

  invokeUnaryCommandAsync<drone::ArmRequest, drone::ArmResponse>(
      client_.get(), connected_, "Arm", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::ArmRequest& rpcRequest) {
        return client.Arm(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::disarm(bool force) {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::DisarmRequest request;
      request.set_force(force ? 1U : 0U);
      return invokeNativeUnaryCommand<native_usv::DisarmRequest, native_usv::DisarmResponse>(
          native.get(), "Disarm", kUsvDisarmMethod, request);
    }

    native_uav::DisarmRequest request;
    request.set_force(force ? 1U : 0U);
    return invokeNativeUnaryCommand<native_uav::DisarmRequest, native_uav::DisarmResponse>(
        native.get(), "Disarm", kUavDisarmMethod, request);
  }

  drone::DisarmRequest request;
  request.setForce(force ? 1U : 0U);

  return invokeUnaryCommand<drone::DisarmRequest, drone::DisarmResponse>(
      client_.get(), connected_, "Disarm", request,
      [](drone::UavService::Client& client, const drone::DisarmRequest& rpcRequest) {
        return client.Disarm(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::disarmAsync(bool force, QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, force]() { return disarm(force); });
    return;
  }

  drone::DisarmRequest request;
  request.setForce(force ? 1U : 0U);

  invokeUnaryCommandAsync<drone::DisarmRequest, drone::DisarmResponse>(
      client_.get(), connected_, "Disarm", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::DisarmRequest& rpcRequest) {
        return client.Disarm(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::takeoff(double altitudeMeters) {
  if (!std::isfinite(altitudeMeters) || altitudeMeters <= 0.0) {
    return makeRejectedResult("Enter a takeoff altitude greater than zero.");
  }

  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      return notImplemented("Takeoff");
    }

    native_uav::TakeoffRequest request;
    request.set_altitude(static_cast<float>(altitudeMeters));
    return invokeNativeUnaryCommand<native_uav::TakeoffRequest, native_uav::TakeoffResponse>(
        native.get(), "Takeoff", kUavTakeoffMethod, request);
  }

  drone::TakeoffRequest request;
  request.setAltitude(static_cast<float>(altitudeMeters));

  return invokeUnaryCommand<drone::TakeoffRequest, drone::TakeoffResponse>(
      client_.get(), connected_, "Takeoff", request,
      [](drone::UavService::Client& client, const drone::TakeoffRequest& rpcRequest) {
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

  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, altitudeMeters]() { return takeoff(altitudeMeters); });
    return;
  }

  drone::TakeoffRequest request;
  request.setAltitude(static_cast<float>(altitudeMeters));

  invokeUnaryCommandAsync<drone::TakeoffRequest, drone::TakeoffResponse>(
      client_.get(), connected_, "Takeoff", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::TakeoffRequest& rpcRequest) {
        return client.Takeoff(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setLandMode() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      return notImplemented("Land");
    }

    native_uav::LandRequest request;
    return invokeNativeUnaryCommand<native_uav::LandRequest, native_uav::LandResponse>(
        native.get(), "Land", kUavLandMethod, request);
  }

  drone::LandRequest request;
  return invokeUnaryCommand<drone::LandRequest, drone::LandResponse>(
      client_.get(), connected_, "Land", request,
      [](drone::UavService::Client& client, const drone::LandRequest& rpcRequest) {
        return client.Land(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setLandModeAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return setLandMode(); });
    return;
  }

  drone::LandRequest request;
  invokeUnaryCommandAsync<drone::LandRequest, drone::LandResponse>(
      client_.get(), connected_, "Land", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::LandRequest& rpcRequest) {
        return client.Land(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setReturnMode() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::ReturnRequest request;
      return invokeNativeUnaryCommand<native_usv::ReturnRequest, native_usv::ReturnResponse>(
          native.get(), "Return", kUsvReturnMethod, request);
    }

    native_uav::ReturnRequest request;
    return invokeNativeUnaryCommand<native_uav::ReturnRequest, native_uav::ReturnResponse>(
        native.get(), "Return", kUavReturnMethod, request);
  }

  drone::ReturnRequest request;
  return invokeUnaryCommand<drone::ReturnRequest, drone::ReturnResponse>(
      client_.get(), connected_, "Return", request,
      [](drone::UavService::Client& client, const drone::ReturnRequest& rpcRequest) {
        return client.Return(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setReturnModeAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return setReturnMode(); });
    return;
  }

  drone::ReturnRequest request;
  invokeUnaryCommandAsync<drone::ReturnRequest, drone::ReturnResponse>(
      client_.get(), connected_, "Return", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::ReturnRequest& rpcRequest) {
        return client.Return(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::setHoldMode() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::HoldRequest request;
      return invokeNativeUnaryCommand<native_usv::HoldRequest, native_usv::HoldResponse>(
          native.get(), "Hold", kUsvHoldMethod, request);
    }

    native_uav::HoldRequest request;
    return invokeNativeUnaryCommand<native_uav::HoldRequest, native_uav::HoldResponse>(
        native.get(), "Hold", kUavHoldMethod, request);
  }

  drone::HoldRequest request;
  return invokeUnaryCommand<drone::HoldRequest, drone::HoldResponse>(
      client_.get(), connected_, "Hold", request,
      [](drone::UavService::Client& client, const drone::HoldRequest& rpcRequest) {
        return client.Hold(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::setHoldModeAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return setHoldMode(); });
    return;
  }

  drone::HoldRequest request;
  invokeUnaryCommandAsync<drone::HoldRequest, drone::HoldResponse>(
      client_.get(), connected_, "Hold", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::HoldRequest& rpcRequest) {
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

  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::HomePosition mslPosition;
      mslPosition.set_lat_deg(homePosition.latitude);
      mslPosition.set_lon_deg(homePosition.longitude);
      mslPosition.set_alt_m(static_cast<float>(homePosition.altitudeMeters));
      mslPosition.set_valid(kHomePositionValid);

      native_usv::SetHomeRequest request;
      *request.mutable_msl_position() = std::move(mslPosition);
      return invokeNativeUnaryCommand<native_usv::SetHomeRequest, native_usv::SetHomeResponse>(
          native.get(), "Set home", kUsvSetHomeMethod, request);
    }

    native_uav::HomePosition mslPosition;
    mslPosition.set_lat_deg(homePosition.latitude);
    mslPosition.set_lon_deg(homePosition.longitude);
    mslPosition.set_alt_m(static_cast<float>(homePosition.altitudeMeters));
    mslPosition.set_valid(kHomePositionValid);

    native_uav::SetHomeRequest request;
    *request.mutable_msl_position() = std::move(mslPosition);
    return invokeNativeUnaryCommand<native_uav::SetHomeRequest, native_uav::SetHomeResponse>(
        native.get(), "Set home", kUavSetHomeMethod, request);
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
      [](drone::UavService::Client& client, const drone::SetHomeRequest& rpcRequest) {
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

  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, homePosition]() { return setHome(homePosition); });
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
      [](drone::UavService::Client& client, const drone::SetHomeRequest& rpcRequest) {
        return client.SetHome(rpcRequest);
      });
}

CommandResult
QGrpcVehicleCommandApi::gotoLocation(const domain::navigation::GeoPoint& targetLocation) {
  if (!isValidLatitude(targetLocation.latitude) || !isValidLongitude(targetLocation.longitude) ||
      !std::isfinite(targetLocation.altitudeMeters)) {
    return makeRejectedResult("Enter a valid target location before sending the command.");
  }

  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::MissionItem item;
      item.set_seq(0U);
      item.set_frame(kMissionFrameGlobalRelativeAlt);
      item.set_command(kMissionCommandNavWaypoint);
      item.set_current(kMissionCurrentTrue);
      item.set_autocontinue(kMissionAutoContinueTrue);
      item.set_param1(0.0F);
      item.set_param2(0.0F);
      item.set_param3(0.0F);
      item.set_param4(0.0F);
      item.set_x(static_cast<std::int32_t>(std::llround(targetLocation.latitude * 1e7)));
      item.set_y(static_cast<std::int32_t>(std::llround(targetLocation.longitude * 1e7)));
      item.set_z(static_cast<float>(targetLocation.altitudeMeters));
      item.set_mission_type(kMissionTypeStandard);

      native_usv::GotoLocationRequest request;
      *request.mutable_item() = std::move(item);
      return invokeNativeUnaryCommand<native_usv::GotoLocationRequest,
                                      native_usv::GotoLocationResponse>(
          native.get(), "Goto location", kUsvGotoLocationMethod, request);
    }

    native_uav::MissionItem item;
    item.set_seq(0U);
    item.set_frame(kMissionFrameGlobalRelativeAlt);
    item.set_command(kMissionCommandNavWaypoint);
    item.set_current(kMissionCurrentTrue);
    item.set_autocontinue(kMissionAutoContinueTrue);
    item.set_param1(0.0F);
    item.set_param2(0.0F);
    item.set_param3(0.0F);
    item.set_param4(0.0F);
    item.set_x(static_cast<std::int32_t>(std::llround(targetLocation.latitude * 1e7)));
    item.set_y(static_cast<std::int32_t>(std::llround(targetLocation.longitude * 1e7)));
    item.set_z(static_cast<float>(targetLocation.altitudeMeters));
    item.set_mission_type(kMissionTypeStandard);

    native_uav::GotoLocationRequest request;
    *request.mutable_item() = std::move(item);
    return invokeNativeUnaryCommand<native_uav::GotoLocationRequest,
                                    native_uav::GotoLocationResponse>(
        native.get(), "Goto location", kUavGotoLocationMethod, request);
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
      [](drone::UavService::Client& client, const drone::GotoLocationRequest& rpcRequest) {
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

  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, targetLocation]() { return gotoLocation(targetLocation); });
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
      [](drone::UavService::Client& client, const drone::GotoLocationRequest& rpcRequest) {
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

  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::UploadMissionRequest request;
      for (std::size_t index = 0; index < missionItems.size(); ++index) {
        const auto rpcMissionItem =
            toNativeUsvRpcMissionItem(missionItems.at(index), static_cast<std::uint16_t>(index));
        if (std::holds_alternative<QString>(rpcMissionItem)) {
          return makeRejectedResult(QString("Mission item %1 is invalid: %2")
                                        .arg(static_cast<qulonglong>(index))
                                        .arg(std::get<QString>(rpcMissionItem)));
        }
        *request.add_mission_items() = std::get<native_usv::MissionItem>(rpcMissionItem);
      }

      return invokeNativeUnaryCommand<native_usv::UploadMissionRequest,
                                      native_usv::UploadMissionResponse>(
          native.get(), "Upload mission", kUsvUploadMissionMethod, request);
    }

    native_uav::UploadMissionRequest request;
    for (std::size_t index = 0; index < missionItems.size(); ++index) {
      const auto rpcMissionItem =
          toNativeUavRpcMissionItem(missionItems.at(index), static_cast<std::uint16_t>(index));
      if (std::holds_alternative<QString>(rpcMissionItem)) {
        return makeRejectedResult(QString("Mission item %1 is invalid: %2")
                                      .arg(static_cast<qulonglong>(index))
                                      .arg(std::get<QString>(rpcMissionItem)));
      }
      *request.add_mission_items() = std::get<native_uav::MissionItem>(rpcMissionItem);
    }

    return invokeNativeUnaryCommand<native_uav::UploadMissionRequest,
                                    native_uav::UploadMissionResponse>(
        native.get(), "Upload mission", kUavUploadMissionMethod, request);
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
      [](drone::UavService::Client& client, const drone::UploadMissionRequest& rpcRequest) {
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

  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this, missionItems]() { return uploadMission(missionItems); });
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
      [](drone::UavService::Client& client, const drone::UploadMissionRequest& rpcRequest) {
        return client.UploadMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::startMission() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::StartMissionRequest request;
      return invokeNativeUnaryCommand<native_usv::StartMissionRequest,
                                      native_usv::StartMissionResponse>(
          native.get(), "Start mission", kUsvStartMissionMethod, request);
    }

    native_uav::StartMissionRequest request;
    return invokeNativeUnaryCommand<native_uav::StartMissionRequest,
                                    native_uav::StartMissionResponse>(
        native.get(), "Start mission", kUavStartMissionMethod, request);
  }

  drone::StartMissionRequest request;
  return invokeUnaryCommand<drone::StartMissionRequest, drone::StartMissionResponse>(
      client_.get(), connected_, "Start mission", request,
      [](drone::UavService::Client& client, const drone::StartMissionRequest& rpcRequest) {
        return client.StartMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::startMissionAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return startMission(); });
    return;
  }

  drone::StartMissionRequest request;
  invokeUnaryCommandAsync<drone::StartMissionRequest, drone::StartMissionResponse>(
      client_.get(), connected_, "Start mission", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::StartMissionRequest& rpcRequest) {
        return client.StartMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::pauseMission() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::PauseMissionRequest request;
      return invokeNativeUnaryCommand<native_usv::PauseMissionRequest,
                                      native_usv::PauseMissionResponse>(
          native.get(), "Pause mission", kUsvPauseMissionMethod, request);
    }

    native_uav::PauseMissionRequest request;
    return invokeNativeUnaryCommand<native_uav::PauseMissionRequest,
                                    native_uav::PauseMissionResponse>(
        native.get(), "Pause mission", kUavPauseMissionMethod, request);
  }

  drone::PauseMissionRequest request;
  return invokeUnaryCommand<drone::PauseMissionRequest, drone::PauseMissionResponse>(
      client_.get(), connected_, "Pause mission", request,
      [](drone::UavService::Client& client, const drone::PauseMissionRequest& rpcRequest) {
        return client.PauseMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::pauseMissionAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return pauseMission(); });
    return;
  }

  drone::PauseMissionRequest request;
  invokeUnaryCommandAsync<drone::PauseMissionRequest, drone::PauseMissionResponse>(
      client_.get(), connected_, "Pause mission", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::PauseMissionRequest& rpcRequest) {
        return client.PauseMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::resumeMission() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::ResumeMissionRequest request;
      return invokeNativeUnaryCommand<native_usv::ResumeMissionRequest,
                                      native_usv::ResumeMissionResponse>(
          native.get(), "Resume mission", kUsvResumeMissionMethod, request);
    }

    native_uav::ResumeMissionRequest request;
    return invokeNativeUnaryCommand<native_uav::ResumeMissionRequest,
                                    native_uav::ResumeMissionResponse>(
        native.get(), "Resume mission", kUavResumeMissionMethod, request);
  }

  drone::ResumeMissionRequest request;
  return invokeUnaryCommand<drone::ResumeMissionRequest, drone::ResumeMissionResponse>(
      client_.get(), connected_, "Resume mission", request,
      [](drone::UavService::Client& client, const drone::ResumeMissionRequest& rpcRequest) {
        return client.ResumeMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::resumeMissionAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return resumeMission(); });
    return;
  }

  drone::ResumeMissionRequest request;
  invokeUnaryCommandAsync<drone::ResumeMissionRequest, drone::ResumeMissionResponse>(
      client_.get(), connected_, "Resume mission", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::ResumeMissionRequest& rpcRequest) {
        return client.ResumeMission(rpcRequest);
      });
}

CommandResult QGrpcVehicleCommandApi::deleteMission() {
  if (const auto native = activeNativeState()) {
    if (usesUsvProto()) {
      native_usv::DeleteMissionRequest request;
      return invokeNativeUnaryCommand<native_usv::DeleteMissionRequest,
                                      native_usv::DeleteMissionResponse>(
          native.get(), "Delete mission", kUsvDeleteMissionMethod, request);
    }

    native_uav::DeleteMissionRequest request;
    return invokeNativeUnaryCommand<native_uav::DeleteMissionRequest,
                                    native_uav::DeleteMissionResponse>(
        native.get(), "Delete mission", kUavDeleteMissionMethod, request);
  }

  drone::DeleteMissionRequest request;
  return invokeUnaryCommand<drone::DeleteMissionRequest, drone::DeleteMissionResponse>(
      client_.get(), connected_, "Delete mission", request,
      [](drone::UavService::Client& client, const drone::DeleteMissionRequest& rpcRequest) {
        return client.DeleteMission(rpcRequest);
      });
}

void QGrpcVehicleCommandApi::deleteMissionAsync(QObject* context, CommandCallback callback) {
  if (activeNativeState() != nullptr) {
    invokeNativeAsync(context, lifetimeGuard_, std::move(callback),
                      [this]() { return deleteMission(); });
    return;
  }

  drone::DeleteMissionRequest request;
  invokeUnaryCommandAsync<drone::DeleteMissionRequest, drone::DeleteMissionResponse>(
      client_.get(), connected_, "Delete mission", request, context, std::move(callback),
      [](drone::UavService::Client& client, const drone::DeleteMissionRequest& rpcRequest) {
        return client.DeleteMission(rpcRequest);
      });
}

bool QGrpcVehicleCommandApi::isConnected() const {
  std::lock_guard<std::mutex> lock(stateMutex_);
  if (backend_ == Backend::Native && nativeGrpc_ != nullptr) {
    return nativeGrpc_->connected;
  }
  return connected_;
}

std::optional<application::vehicle::TelemetrySnapshot>
QGrpcVehicleCommandApi::latestTelemetry() const {
  // Snapshot the native state under stateMutex_, then read its telemetry under
  // the state's own mutex — never hold both locks at once.
  std::shared_ptr<NativeGrpcState> native;
  {
    std::lock_guard<std::mutex> lock(stateMutex_);
    if (backend_ != Backend::Native || nativeGrpc_ == nullptr) {
      return latestTelemetry_;
    }
    native = nativeGrpc_;
  }
  std::lock_guard<std::mutex> lock(native->telemetryMutex);
  return native->latestTelemetry;
}

CommandResult QGrpcVehicleCommandApi::notImplemented(const char* actionName) const {
  return makeRejectedResult(QString("%1 is not wired to QgRPC yet.").arg(actionName));
}

} // namespace e2c::infrastructure::vehicle
