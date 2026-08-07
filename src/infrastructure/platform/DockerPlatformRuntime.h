#pragma once

#include "application/platform/PlatformRuntimeApi.h"

#include <QHash>
#include <QPointer>
#include <QString>

#include <memory>

class QProcess;

namespace e2c::infrastructure::platform {

class DockerPlatformRuntime final : public QObject,
                                    public application::platform::PlatformRuntimeApi {
  Q_OBJECT

public:
  explicit DockerPlatformRuntime(QString orchestratorRoot, QObject* parent = nullptr);
  ~DockerPlatformRuntime() override;

  QVector<application::platform::PlatformDefinition> listPlatforms() const override;
  QString configurationError() const override;
  void preflight(QObject* context, ResultCallback callback) override;
  void start(const application::platform::PlatformStartRequest& request, QObject* context,
             ProgressCallback progress, ResultCallback callback) override;
  void stop(const application::platform::PlatformRuntimeHandle& handle, QObject* context,
            ResultCallback callback) override;
  void stopAll(QObject* context, ResultCallback callback) override;

  QString orchestratorRoot() const;
  static QString resolveOrchestratorRoot(const QStringList& candidates);
  static int selectAvailablePort(int firstPort, int lastPort,
                                 const std::function<bool(int)>& isAvailable);
  static int findFreeTcpPort(int firstPort = 50051, int lastPort = 50150);
  static int findFreeUdpPort(int firstPort = 14550, int lastPort = 14649);
  static QStringList containerArguments(const application::platform::PlatformDefinition& definition,
                                        const application::platform::PlatformStartRequest& request,
                                        const application::platform::PlatformRuntimeHandle& handle,
                                        const QString& sessionId, bool useMavproxy);
  static QStringList mavproxyArguments(const application::platform::PlatformStartRequest& request,
                                       int relayPort, const QString& stateDirectory);

private:
  struct RuntimeRecord {
    application::platform::PlatformRuntimeHandle handle;
    QPointer<QProcess> mavproxy;
  };

  using CommandCallback = std::function<void(bool, QString)>;

  void loadCatalog();
  void runCommand(const QString& program, const QStringList& arguments, QObject* context,
                  const std::function<void(const QString&)>& output, CommandCallback callback);
  void startAfterPreflight(const application::platform::PlatformStartRequest& request,
                           const application::platform::PlatformDefinition& definition,
                           QObject* context, ProgressCallback progress, ResultCallback callback);
  void ensureMavproxy(const application::platform::PlatformStartRequest& request, int relayPort,
                      QObject* context, ProgressCallback progress,
                      std::function<void(bool, QString, QProcess*)> callback);
  void launchContainer(const application::platform::PlatformStartRequest& request,
                       const application::platform::PlatformDefinition& definition, int grpcPort,
                       int mavlinkPort, QProcess* mavproxy, QObject* context,
                       ProgressCallback progress, ResultCallback callback);
  void waitForGrpc(const application::platform::PlatformRuntimeHandle& handle, QObject* context,
                   ProgressCallback progress, ResultCallback callback, int attemptsRemaining = 80);
  void cleanupFailedStart(const application::platform::PlatformRuntimeHandle& handle,
                          QProcess* mavproxy, QObject* context, const QString& message,
                          const QString& details, ResultCallback callback);
  void stopNext(const QList<application::platform::PlatformRuntimeHandle>& handles, int index,
                QObject* context, ResultCallback callback, QStringList errors);

  const application::platform::PlatformDefinition* definitionForId(const QString& id) const;

  QString orchestratorRoot_;
  QString composeFile_;
  QString configurationError_;
  QString sessionId_;
  QVector<application::platform::PlatformDefinition> platforms_;
  QHash<QString, RuntimeRecord> runtimesByContainer_;
};

} // namespace e2c::infrastructure::platform
