#include "infrastructure/platform/DockerPlatformRuntime.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTimer>
#include <QUdpSocket>
#include <QUuid>

#include <utility>

namespace e2c::infrastructure::platform {

using application::platform::PlatformDefinition;
using application::platform::PlatformOperationResult;
using application::platform::PlatformRuntimeHandle;
using application::platform::PlatformStartRequest;
using application::platform::VehicleTransport;

namespace {

PlatformOperationResult rejected(const QString& message, const QString& details = {}) {
  return {false, message, details, {}};
}

PlatformOperationResult accepted(const QString& message, const PlatformRuntimeHandle& handle = {}) {
  return {true, message, {}, handle};
}

QString compactContainerSuffix(QString assetId) {
  assetId = assetId.toLower();
  assetId.replace(QRegularExpression("[^a-z0-9_.-]"), "-");
  assetId = assetId.left(40);
  return assetId.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces).left(12) : assetId;
}

QString mavproxyExecutable(const QString& environmentRoot) {
#ifdef Q_OS_WIN
  return QDir(environmentRoot).filePath("Scripts/mavproxy.exe");
#else
  return QDir(environmentRoot).filePath("bin/mavproxy.py");
#endif
}

QString venvPython(const QString& environmentRoot) {
#ifdef Q_OS_WIN
  return QDir(environmentRoot).filePath("Scripts/python.exe");
#else
  return QDir(environmentRoot).filePath("bin/python3");
#endif
}

} // namespace

DockerPlatformRuntime::DockerPlatformRuntime(QString orchestratorRoot, QObject* parent)
    : QObject(parent), orchestratorRoot_(QDir(orchestratorRoot).absolutePath()),
      sessionId_(QUuid::createUuid().toString(QUuid::WithoutBraces)) {
  loadCatalog();
}

DockerPlatformRuntime::~DockerPlatformRuntime() {
  for (auto& record : runtimesByContainer_) {
    if (record.mavproxy != nullptr) {
      record.mavproxy->terminate();
      if (!record.mavproxy->waitForFinished(500)) {
        record.mavproxy->kill();
      }
    }
  }
}

QVector<PlatformDefinition> DockerPlatformRuntime::listPlatforms() const {
  return platforms_;
}

QString DockerPlatformRuntime::configurationError() const {
  return configurationError_;
}

QString DockerPlatformRuntime::orchestratorRoot() const {
  return orchestratorRoot_;
}

QString DockerPlatformRuntime::resolveOrchestratorRoot(const QStringList& candidates) {
  for (const auto& candidate : candidates) {
    if (!candidate.trimmed().isEmpty() &&
        QFileInfo::exists(QDir(candidate).filePath("managed-platforms.json")) &&
        QFileInfo::exists(QDir(candidate).filePath("docker-compose.managed.yaml"))) {
      return QDir(candidate).absolutePath();
    }
  }
  return {};
}

QStringList DockerPlatformRuntime::containerArguments(const PlatformDefinition& definition,
                                                      const PlatformStartRequest& request,
                                                      const PlatformRuntimeHandle& handle,
                                                      const QString& sessionId, bool useMavproxy) {
  QStringList arguments{
      "run",
      "--detach",
      "--name",
      handle.containerName,
      "--label",
      "io.e2c.managed=true",
      "--label",
      QString("io.e2c.session=%1").arg(sessionId),
      "--label",
      QString("io.e2c.asset=%1").arg(request.assetId),
      "--label",
      QString("io.e2c.platform=%1").arg(request.platformId),
      "--restart",
      "no",
      "--publish",
      QString("127.0.0.1:%1:%2").arg(handle.grpcHostPort).arg(definition.grpcContainerPort),
      "--env",
      QString("LISTEN_ADDRESS=0.0.0.0:%1").arg(definition.grpcContainerPort),
  };

  if (request.transport == VehicleTransport::UdpListener || useMavproxy) {
    arguments
        << "--publish"
        << QString("%1:%2/udp").arg(handle.mavlinkHostPort).arg(definition.mavlinkContainerPort)
        << "--env"
        << QString("VEHICLE_CONNECTION=udpin://0.0.0.0:%1").arg(definition.mavlinkContainerPort);
  } else {
#ifdef Q_OS_LINUX
    arguments << "--device" << QString("%1:%1").arg(request.serialDevice) << "--env"
              << QString("VEHICLE_CONNECTION=serial://%1:%2")
                     .arg(request.serialDevice)
                     .arg(request.serialBaudRate);
#endif
  }
  arguments << definition.image;
  return arguments;
}

QStringList DockerPlatformRuntime::mavproxyArguments(const PlatformStartRequest& request,
                                                     int relayPort, const QString& stateDirectory) {
  return {QString("--master=%1,%2").arg(request.serialDevice).arg(request.serialBaudRate),
          QString("--out=udp:127.0.0.1:%1").arg(relayPort), "--non-interactive",
          QString("--state-basedir=%1").arg(stateDirectory)};
}

void DockerPlatformRuntime::loadCatalog() {
  const QString catalogPath = QDir(orchestratorRoot_).filePath("managed-platforms.json");
  QFile catalogFile(catalogPath);
  if (!catalogFile.open(QIODevice::ReadOnly)) {
    configurationError_ = QString("Managed platform catalog was not found at %1.").arg(catalogPath);
    return;
  }

  QJsonParseError parseError;
  const auto document = QJsonDocument::fromJson(catalogFile.readAll(), &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    configurationError_ =
        QString("Managed platform catalog is invalid: %1").arg(parseError.errorString());
    return;
  }

  const auto root = document.object();
  if (root.value("schemaVersion").toInt() != 1) {
    configurationError_ = "Managed platform catalog uses an unsupported schema version.";
    return;
  }

  composeFile_ = QDir(orchestratorRoot_).filePath(root.value("composeFile").toString());
  if (!QFileInfo::exists(composeFile_)) {
    configurationError_ = QString("Managed Compose file was not found at %1.").arg(composeFile_);
    return;
  }

  for (const auto& value : root.value("platforms").toArray()) {
    const auto object = value.toObject();
    PlatformDefinition definition;
    definition.id = object.value("id").toString().trimmed();
    definition.displayName = object.value("displayName").toString().trimmed();
    definition.assetTypeId = object.value("assetTypeId").toString().trimmed();
    definition.composeService = object.value("composeService").toString().trimmed();
    definition.buildContext = object.value("buildContext").toString().trimmed();
    definition.image = object.value("image").toString().trimmed();
    definition.grpcContainerPort = object.value("grpcContainerPort").toInt();
    definition.mavlinkContainerPort = object.value("mavlinkContainerPort").toInt();
    const auto transports = object.value("transports").toArray();
    for (const auto& transport : transports) {
      definition.supportsUdp |= transport.toString() == "udp";
      definition.supportsSerial |= transport.toString() == "serial";
    }
    if (definition.id.isEmpty() || definition.displayName.isEmpty() ||
        definition.assetTypeId.isEmpty() || definition.composeService.isEmpty() ||
        definition.buildContext.isEmpty() || definition.image.isEmpty() ||
        !QFileInfo::exists(
            QDir(orchestratorRoot_).filePath(definition.buildContext + "/Dockerfile")) ||
        definition.grpcContainerPort <= 0 || definition.mavlinkContainerPort <= 0) {
      configurationError_ = "Managed platform catalog contains an incomplete platform entry.";
      platforms_.clear();
      return;
    }
    platforms_.push_back(definition);
  }

  if (platforms_.isEmpty()) {
    configurationError_ = "Managed platform catalog does not contain any platforms.";
  }
}

void DockerPlatformRuntime::runCommand(const QString& program, const QStringList& arguments,
                                       QObject* context,
                                       const std::function<void(const QString&)>& output,
                                       CommandCallback callback) {
  auto* process = new QProcess(this);
  process->setWorkingDirectory(orchestratorRoot_);
  process->setProcessChannelMode(QProcess::MergedChannels);
  auto collected = std::make_shared<QString>();
  QPointer<QObject> callbackContext(context);
  const bool hadContext = context != nullptr;

  if (context != nullptr) {
    connect(context, &QObject::destroyed, process, [process]() {
      if (process->state() != QProcess::NotRunning) {
        process->terminate();
      }
    });
  }

  connect(process, &QProcess::readyRead, process, [process, collected, output]() {
    const QString chunk = QString::fromLocal8Bit(process->readAll());
    collected->append(chunk);
    if (output && !chunk.trimmed().isEmpty()) {
      output(chunk.trimmed());
    }
  });
  connect(
      process, &QProcess::errorOccurred, process,
      [process, collected, callback, callbackContext, hadContext](QProcess::ProcessError error) {
        if (error != QProcess::FailedToStart) {
          return;
        }
        if ((callbackContext != nullptr || !hadContext) && callback) {
          callback(false, collected->isEmpty() ? process->errorString() : *collected);
        }
        process->deleteLater();
      });
  connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), process,
          [process, collected, callback, callbackContext, hadContext](int exitCode,
                                                                      QProcess::ExitStatus status) {
            collected->append(QString::fromLocal8Bit(process->readAll()));
            if ((callbackContext != nullptr || !hadContext) && callback) {
              callback(status == QProcess::NormalExit && exitCode == 0, collected->trimmed());
            }
            process->deleteLater();
          });
  process->start(program, arguments);
}

void DockerPlatformRuntime::preflight(QObject* context, ResultCallback callback) {
  if (!configurationError_.isEmpty()) {
    callback(rejected("Managed platform configuration is unavailable.", configurationError_));
    return;
  }
  if (QStandardPaths::findExecutable("docker").isEmpty()) {
    callback(rejected("Docker CLI was not found.",
                      "Install Docker Desktop, OrbStack, or Docker Engine."));
    return;
  }

  runCommand(
      "docker", {"compose", "version"}, context, {},
      [this, context, callback = std::move(callback)](bool ok, QString details) mutable {
        if (!ok) {
          callback(rejected("Docker Compose is unavailable.", details));
          return;
        }
        runCommand(
            "docker",
            {"compose", "-f", composeFile_, "--project-name", "e2c-managed-build", "config",
             "--quiet"},
            context, {},
            [this, context, callback = std::move(callback)](bool configOk,
                                                            QString configDetails) mutable {
              if (!configOk) {
                callback(rejected("Managed Compose configuration is invalid.", configDetails));
                return;
              }
              runCommand(
                  "docker", {"info", "--format", "{{.ServerVersion}}"}, context, {},
                  [this, context, callback = std::move(callback)](bool daemonOk,
                                                                  QString daemonDetails) mutable {
                    if (!daemonOk) {
                      callback(rejected("Docker daemon is unavailable.", daemonDetails));
                      return;
                    }
                    runCommand(
                        "docker",
                        {"ps", "-a", "--filter", "label=io.e2c.managed=true", "--filter",
                         QString("label=io.e2c.session=%1").arg(sessionId_), "--filter",
                         "status=exited", "--format", "{{.Names}}"},
                        context, {},
                        [this, context,
                         callback = std::move(callback)](bool listed, QString namesOutput) mutable {
                          if (!listed || namesOutput.trimmed().isEmpty()) {
                            callback(accepted("Docker is ready."));
                            return;
                          }
                          QStringList removeArguments{"rm"};
                          removeArguments.append(namesOutput.split('\n', Qt::SkipEmptyParts));
                          runCommand("docker", removeArguments, context, {},
                                     [callback = std::move(callback)](bool removed,
                                                                      QString details) mutable {
                                       callback(
                                           removed
                                               ? accepted("Docker is ready.")
                                               : rejected("Stale managed container cleanup failed.",
                                                          details));
                                     });
                        });
                  });
            });
      });
}

const PlatformDefinition* DockerPlatformRuntime::definitionForId(const QString& id) const {
  for (const auto& definition : platforms_) {
    if (definition.id == id) {
      return &definition;
    }
  }
  return nullptr;
}

int DockerPlatformRuntime::selectAvailablePort(int firstPort, int lastPort,
                                               const std::function<bool(int)>& isAvailable) {
  for (int port = firstPort; port <= lastPort; ++port) {
    if (isAvailable(port)) {
      return port;
    }
  }
  return 0;
}

int DockerPlatformRuntime::findFreeTcpPort(int firstPort, int lastPort) {
  return selectAvailablePort(firstPort, lastPort, [](int port) {
    QTcpServer probe;
    if (probe.listen(QHostAddress::LocalHost, static_cast<quint16>(port))) {
      probe.close();
      return true;
    }
    return false;
  });
}

int DockerPlatformRuntime::findFreeUdpPort(int firstPort, int lastPort) {
  return selectAvailablePort(firstPort, lastPort, [](int port) {
    QUdpSocket probe;
    if (probe.bind(QHostAddress::AnyIPv4, static_cast<quint16>(port))) {
      probe.close();
      return true;
    }
    return false;
  });
}

void DockerPlatformRuntime::start(const PlatformStartRequest& request, QObject* context,
                                  ProgressCallback progress, ResultCallback callback) {
  const auto* definition = definitionForId(request.platformId);
  if (definition == nullptr) {
    callback(rejected("The selected managed platform is not available."));
    return;
  }
  if (request.assetId.trimmed().isEmpty()) {
    callback(rejected("A managed asset requires a stable asset ID."));
    return;
  }
  if (request.transport == VehicleTransport::UdpListener && !definition->supportsUdp) {
    callback(rejected("The selected platform does not support UDP provisioning."));
    return;
  }
  if (request.transport == VehicleTransport::Serial && !definition->supportsSerial) {
    callback(rejected("The selected platform does not support serial provisioning."));
    return;
  }
  if (request.transport == VehicleTransport::Serial && request.serialDevice.trimmed().isEmpty()) {
    callback(rejected("Select a serial device before starting the platform server."));
    return;
  }

  if (progress) {
    progress("Checking Docker", "Validating Docker, Compose, and daemon access...");
  }
  preflight(context, [this, request, definition = *definition, context, progress,
                      callback = std::move(callback)](PlatformOperationResult result) mutable {
    if (!result.accepted) {
      callback(std::move(result));
      return;
    }
    startAfterPreflight(request, definition, context, progress, std::move(callback));
  });
}

void DockerPlatformRuntime::startAfterPreflight(const PlatformStartRequest& request,
                                                const PlatformDefinition& definition,
                                                QObject* context, ProgressCallback progress,
                                                ResultCallback callback) {
  const int grpcPort = findFreeTcpPort();
  bool requiresUdpPort = request.transport == VehicleTransport::UdpListener;
#ifdef Q_OS_MAC
  requiresUdpPort |= request.transport == VehicleTransport::Serial;
#endif
  const int mavlinkPort = request.mavlinkHostPort > 0 ? request.mavlinkHostPort
                                                      : (requiresUdpPort ? findFreeUdpPort() : 0);
  if (grpcPort == 0 || (requiresUdpPort && mavlinkPort == 0)) {
    callback(rejected("No free local port is available for the managed platform server."));
    return;
  }
  if (requiresUdpPort && request.mavlinkHostPort > 0) {
    QUdpSocket probe;
    if (!probe.bind(QHostAddress::AnyIPv4, static_cast<quint16>(request.mavlinkHostPort))) {
      callback(rejected(QString("UDP port %1 is already in use.").arg(request.mavlinkHostPort)));
      return;
    }
  }
#if defined(Q_OS_LINUX)
  if (request.transport == VehicleTransport::Serial && !QFileInfo::exists(request.serialDevice)) {
    callback(rejected(QString("Serial device %1 does not exist.").arg(request.serialDevice)));
    return;
  }
#endif

  if (progress) {
    progress("Building SDK", QString("Building %1...").arg(definition.displayName));
  }
  runCommand(
      "docker",
      {"compose", "-f", composeFile_, "--project-name", "e2c-managed-build", "build",
       definition.composeService},
      context,
      [progress](const QString& detail) {
        if (progress) {
          progress("Building SDK", detail);
        }
      },
      [this, request, definition, grpcPort, mavlinkPort, context, progress,
       callback = std::move(callback)](bool ok, QString details) mutable {
        if (!ok) {
          callback(rejected("The managed SDK image could not be built.", details));
          return;
        }
#ifdef Q_OS_MAC
        if (request.transport == VehicleTransport::Serial) {
          ensureMavproxy(request, mavlinkPort, context, progress,
                         [this, request, definition, grpcPort, mavlinkPort, context, progress,
                          callback = std::move(callback)](bool proxyOk, QString proxyDetails,
                                                          QProcess* mavproxy) mutable {
                           if (!proxyOk) {
                             callback(rejected("MAVProxy could not be started.", proxyDetails));
                             return;
                           }
                           launchContainer(request, definition, grpcPort, mavlinkPort, mavproxy,
                                           context, progress, std::move(callback));
                         });
          return;
        }
#endif
        launchContainer(request, definition, grpcPort, mavlinkPort, nullptr, context, progress,
                        std::move(callback));
      });
}

void DockerPlatformRuntime::ensureMavproxy(const PlatformStartRequest& request, int relayPort,
                                           QObject* context, ProgressCallback progress,
                                           std::function<void(bool, QString, QProcess*)> callback) {
  const QString appData = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  const QString environmentRoot = QDir(appData).filePath("runtime/mavproxy-1.8.74");
  const QString executable = mavproxyExecutable(environmentRoot);

  auto launch = [this, request, relayPort, environmentRoot, executable, appData, context, progress,
                 callback = std::move(callback)]() mutable {
    if (progress) {
      progress("Starting MAVProxy",
               QString("Forwarding %1 to UDP %2...").arg(request.serialDevice).arg(relayPort));
    }
    QDir().mkpath(
        QDir(appData).filePath(QString("runtime/mavproxy-state/%1").arg(request.assetId)));
    auto* process = new QProcess(this);
    process->setProcessChannelMode(QProcess::MergedChannels);
    process->setWorkingDirectory(
        QDir(appData).filePath(QString("runtime/mavproxy-state/%1").arg(request.assetId)));
    QPointer<QObject> callbackContext(context);
    auto completion =
        std::make_shared<std::function<void(bool, QString, QProcess*)>>(std::move(callback));
    auto finish = [completion](bool ok, QString details, QProcess* runningProcess) mutable {
      if (*completion) {
        auto callbackOnce = std::move(*completion);
        *completion = {};
        callbackOnce(ok, std::move(details), runningProcess);
      }
    };
    connect(process, &QProcess::started, process, [process, finish, callbackContext]() mutable {
      if (callbackContext != nullptr) {
        finish(true, {}, process);
      }
    });
    if (context != nullptr) {
      connect(context, &QObject::destroyed, process, [process]() {
        if (process->state() != QProcess::NotRunning) {
          process->terminate();
        }
      });
    }
    connect(process, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), process,
            &QObject::deleteLater);
    connect(process, &QProcess::errorOccurred, process,
            [process, finish, callbackContext](QProcess::ProcessError error) mutable {
              if (error == QProcess::FailedToStart && callbackContext != nullptr) {
                finish(false, process->errorString(), nullptr);
                process->deleteLater();
              }
            });
    process->start(executable, mavproxyArguments(request, relayPort, process->workingDirectory()));
  };

  if (QFileInfo(executable).isExecutable()) {
    launch();
    return;
  }

  const QString python = QStandardPaths::findExecutable("python3");
  if (python.isEmpty()) {
    callback(false, "Python 3 is required to install the macOS serial relay.", nullptr);
    return;
  }
  QDir().mkpath(QFileInfo(environmentRoot).absolutePath());
  if (progress) {
    progress("Installing MAVProxy", "Creating an isolated E2C Python environment...");
  }
  runCommand(
      python, {"-m", "venv", environmentRoot}, context, {},
      [this, environmentRoot, context, progress, launch = std::move(launch),
       callback](bool venvOk, QString venvDetails) mutable {
        if (!venvOk) {
          callback(false, venvDetails, nullptr);
          return;
        }
        if (progress) {
          progress("Installing MAVProxy", "Installing MAVProxy 1.8.74...");
        }
        runCommand(
            venvPython(environmentRoot),
            {"-m", "pip", "install", "--disable-pip-version-check", "MAVProxy==1.8.74"}, context,
            [progress](const QString& detail) {
              if (progress) {
                progress("Installing MAVProxy", detail);
              }
            },
            [launch = std::move(launch), callback](bool installOk, QString installDetails) mutable {
              if (!installOk) {
                callback(false, installDetails, nullptr);
                return;
              }
              launch();
            });
      });
}

void DockerPlatformRuntime::launchContainer(const PlatformStartRequest& request,
                                            const PlatformDefinition& definition, int grpcPort,
                                            int mavlinkPort, QProcess* mavproxy, QObject* context,
                                            ProgressCallback progress, ResultCallback callback) {
  PlatformRuntimeHandle handle;
  handle.assetId = request.assetId;
  handle.platformId = request.platformId;
  handle.containerName = QString("e2c-managed-%1").arg(compactContainerSuffix(request.assetId));
  handle.grpcHostPort = grpcPort;
  handle.mavlinkHostPort = mavlinkPort;
  handle.grpcEndpoint = QString("http://127.0.0.1:%1").arg(grpcPort);
  handle.hasMavproxySidecar = mavproxy != nullptr;

  if (request.transport == VehicleTransport::Serial && mavproxy == nullptr) {
#ifndef Q_OS_LINUX
    callback(rejected("Direct serial container mapping is supported only on Linux."));
    return;
#endif
  }
  const QStringList arguments =
      containerArguments(definition, request, handle, sessionId_, mavproxy != nullptr);

  if (progress) {
    progress("Starting server", QString("Starting %1...").arg(definition.displayName));
  }
  runCommand("docker", arguments, context, {},
             [this, handle, mavproxy, context, progress,
              callback = std::move(callback)](bool ok, QString details) mutable {
               if (!ok) {
                 if (mavproxy != nullptr) {
                   mavproxy->terminate();
                   mavproxy->deleteLater();
                 }
                 callback(
                     rejected("The managed platform container could not be started.", details));
                 return;
               }
               runtimesByContainer_.insert(handle.containerName, {handle, mavproxy});
               waitForGrpc(handle, context, progress, std::move(callback));
             });
}

void DockerPlatformRuntime::waitForGrpc(const PlatformRuntimeHandle& handle, QObject* context,
                                        ProgressCallback progress, ResultCallback callback,
                                        int attemptsRemaining) {
  if (progress) {
    progress("Waiting for server", QString("Waiting for %1...").arg(handle.grpcEndpoint));
  }
  QTcpSocket probe;
  probe.connectToHost(QHostAddress::LocalHost, static_cast<quint16>(handle.grpcHostPort));
  if (probe.waitForConnected(100)) {
    callback(accepted("Managed platform server is ready.", handle));
    return;
  }
  if (attemptsRemaining <= 0) {
    runCommand("docker", {"logs", "--tail", "100", handle.containerName}, context, {},
               [this, handle, context, callback = std::move(callback)](bool, QString logs) mutable {
                 cleanupFailedStart(handle, nullptr, context,
                                    "The managed platform server did not become ready.", logs,
                                    std::move(callback));
               });
    return;
  }
  QPointer<QObject> callbackContext(context);
  QTimer::singleShot(250, this,
                     [this, handle, callbackContext, progress, callback = std::move(callback),
                      attemptsRemaining]() mutable {
                       if (callbackContext == nullptr) {
                         return;
                       }
                       waitForGrpc(handle, callbackContext, progress, std::move(callback),
                                   attemptsRemaining - 1);
                     });
}

void DockerPlatformRuntime::cleanupFailedStart(const PlatformRuntimeHandle& handle,
                                               QProcess* mavproxy, QObject* context,
                                               const QString& message, const QString& details,
                                               ResultCallback callback) {
  const auto record = runtimesByContainer_.take(handle.containerName);
  QProcess* sidecar = mavproxy != nullptr ? mavproxy : record.mavproxy.data();
  stop(
      handle, context,
      [sidecar, message, details, callback = std::move(callback)](PlatformOperationResult) mutable {
        if (sidecar != nullptr) {
          sidecar->terminate();
          sidecar->deleteLater();
        }
        callback(rejected(message, details));
      });
}

void DockerPlatformRuntime::stop(const PlatformRuntimeHandle& handle, QObject* context,
                                 ResultCallback callback) {
  const auto record = runtimesByContainer_.value(handle.containerName);
  runCommand("docker",
             {"inspect", "--format", "{{ index .Config.Labels \"io.e2c.session\" }}",
              handle.containerName},
             context, {},
             [this, handle, record, context,
              callback = std::move(callback)](bool inspected, QString label) mutable {
               if (!inspected) {
                 if (!label.contains("No such object", Qt::CaseInsensitive) &&
                     !label.contains("No such container", Qt::CaseInsensitive)) {
                   callback(rejected("Managed platform ownership could not be verified.", label));
                   return;
                 }
                 runtimesByContainer_.remove(handle.containerName);
                 if (record.mavproxy != nullptr) {
                   record.mavproxy->terminate();
                   record.mavproxy->deleteLater();
                 }
                 callback(accepted("Managed platform container is already absent."));
                 return;
               }
               if (label.trimmed() != sessionId_) {
                 callback(
                     rejected("Refusing to remove a container not owned by this E2C session."));
                 return;
               }
               runCommand("docker", {"rm", "-f", handle.containerName}, context, {},
                          [this, handle, record,
                           callback = std::move(callback)](bool removed, QString details) mutable {
                            if (!removed) {
                              callback(rejected("Managed platform cleanup failed.", details));
                              return;
                            }
                            runtimesByContainer_.remove(handle.containerName);
                            if (record.mavproxy != nullptr) {
                              record.mavproxy->terminate();
                              record.mavproxy->deleteLater();
                            }
                            callback(accepted("Managed platform stopped."));
                          });
             });
}

void DockerPlatformRuntime::stopNext(const QList<PlatformRuntimeHandle>& handles, int index,
                                     QObject* context, ResultCallback callback,
                                     QStringList errors) {
  if (index >= handles.size()) {
    callback(errors.isEmpty() ? accepted("All managed platform servers stopped.")
                              : rejected("Some managed platform servers could not be stopped.",
                                         errors.join('\n')));
    return;
  }
  stop(handles[index], context,
       [this, handles, index, context, callback = std::move(callback),
        errors = std::move(errors)](PlatformOperationResult result) mutable {
         if (!result.accepted) {
           errors << result.message +
                         (result.details.isEmpty() ? QString() : ": " + result.details);
         }
         stopNext(handles, index + 1, context, std::move(callback), std::move(errors));
       });
}

void DockerPlatformRuntime::stopAll(QObject* context, ResultCallback callback) {
  QList<PlatformRuntimeHandle> handles;
  for (const auto& record : runtimesByContainer_) {
    handles << record.handle;
  }
  stopNext(handles, 0, context, std::move(callback), {});
}

} // namespace e2c::infrastructure::platform
