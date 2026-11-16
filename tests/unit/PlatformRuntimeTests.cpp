#include "infrastructure/platform/DockerPlatformRuntime.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

namespace {

bool writeFile(const QString& path, const QByteArray& contents) {
  QFile file(path);
  return file.open(QIODevice::WriteOnly) && file.write(contents) == contents.size();
}

} // namespace

class PlatformRuntimeTests : public QObject {
  Q_OBJECT

private slots:
  void loadsVersionedManagedPlatformCatalog();
  void rejectsUnsupportedCatalogSchema();
  void rejectsMissingSdkDockerfile();
  void resolvesOrchestratorRootsInPriorityOrder();
  void selectsNextAvailablePort();
  void buildsOwnedLoopbackDockerArguments();
  void buildsLinuxSerialMapping();
  void buildsMacSerialRelayArguments();
};

void PlatformRuntimeTests::loadsVersionedManagedPlatformCatalog() {
  QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath("docker-compose.managed.yaml"), "services: {}\n"));
  QVERIFY(QDir().mkpath(root.filePath("platforms/ardupilot")));
  QVERIFY(writeFile(root.filePath("platforms/ardupilot/Dockerfile"), "FROM scratch\n"));
  QVERIFY(writeFile(root.filePath("managed-platforms.json"), R"JSON({
    "schemaVersion": 1,
    "composeFile": "docker-compose.managed.yaml",
    "platforms": [{
      "id": "ardupilot-uav",
      "displayName": "ArduPilot UAV",
      "assetTypeId": "uav",
      "composeService": "e2c-managed-ardupilot-uav",
      "buildContext": "platforms/ardupilot",
      "image": "e2c/ardupilot-uav-sdk:managed",
      "grpcContainerPort": 50051,
      "mavlinkContainerPort": 14550,
      "transports": ["udp", "serial"]
    }]
  })JSON"));

  e2c::infrastructure::platform::DockerPlatformRuntime runtime(root.path());
  QVERIFY(runtime.configurationError().isEmpty());
  QCOMPARE(runtime.listPlatforms().size(), 1);
  const auto platform = runtime.listPlatforms().constFirst();
  QCOMPARE(platform.id, QString("ardupilot-uav"));
  QCOMPARE(platform.assetTypeId, QString("uav"));
  QVERIFY(platform.supportsUdp);
  QVERIFY(platform.supportsSerial);
}

void PlatformRuntimeTests::rejectsUnsupportedCatalogSchema() {
  QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath("docker-compose.managed.yaml"), "services: {}\n"));
  QVERIFY(
      writeFile(root.filePath("managed-platforms.json"),
                R"JSON({"schemaVersion": 99, "composeFile": "docker-compose.managed.yaml"})JSON"));

  e2c::infrastructure::platform::DockerPlatformRuntime runtime(root.path());
  QVERIFY(runtime.listPlatforms().isEmpty());
  QVERIFY(runtime.configurationError().contains("unsupported schema"));
}

void PlatformRuntimeTests::rejectsMissingSdkDockerfile() {
  QTemporaryDir root;
  QVERIFY(root.isValid());
  QVERIFY(writeFile(root.filePath("docker-compose.managed.yaml"), "services: {}\n"));
  QVERIFY(writeFile(root.filePath("managed-platforms.json"), R"JSON({
    "schemaVersion": 1,
    "composeFile": "docker-compose.managed.yaml",
    "platforms": [{
      "id": "missing-sdk",
      "displayName": "Missing SDK",
      "assetTypeId": "uav",
      "composeService": "missing-sdk",
      "buildContext": "platforms/missing-sdk",
      "image": "e2c/missing:managed",
      "grpcContainerPort": 50051,
      "mavlinkContainerPort": 14550,
      "transports": ["udp"]
    }]
  })JSON"));

  e2c::infrastructure::platform::DockerPlatformRuntime runtime(root.path());
  QVERIFY(runtime.listPlatforms().isEmpty());
  QVERIFY(runtime.configurationError().contains("incomplete platform entry"));
}

void PlatformRuntimeTests::resolvesOrchestratorRootsInPriorityOrder() {
  QTemporaryDir environmentRoot;
  QTemporaryDir savedRoot;
  QTemporaryDir developmentRoot;
  QVERIFY(environmentRoot.isValid());
  QVERIFY(savedRoot.isValid());
  QVERIFY(developmentRoot.isValid());
  for (const auto& root : {environmentRoot.path(), savedRoot.path(), developmentRoot.path()}) {
    QVERIFY(writeFile(QDir(root).filePath("managed-platforms.json"), "{}\n"));
    QVERIFY(writeFile(QDir(root).filePath("docker-compose.managed.yaml"), "services: {}\n"));
  }

  QCOMPARE(e2c::infrastructure::platform::DockerPlatformRuntime::resolveOrchestratorRoot(
               {environmentRoot.path(), savedRoot.path(), developmentRoot.path()}),
           QDir(environmentRoot.path()).absolutePath());
  QCOMPARE(e2c::infrastructure::platform::DockerPlatformRuntime::resolveOrchestratorRoot(
               {"/missing/e2c", savedRoot.path(), developmentRoot.path()}),
           QDir(savedRoot.path()).absolutePath());
}

void PlatformRuntimeTests::selectsNextAvailablePort() {
  const int selected = e2c::infrastructure::platform::DockerPlatformRuntime::selectAvailablePort(
      50051, 50055, [](int port) { return port == 50053; });
  QCOMPARE(selected, 50053);
  QCOMPARE(e2c::infrastructure::platform::DockerPlatformRuntime::selectAvailablePort(
               50051, 50052, [](int) { return false; }),
           0);
}

void PlatformRuntimeTests::buildsOwnedLoopbackDockerArguments() {
  using namespace e2c::application::platform;
  const PlatformDefinition definition{
      "ardupilot-uav",     "ArduPilot UAV", "uav", "service", "platforms/ardupilot",
      "e2c/image:managed", 50051,           14550, true,      true};
  const PlatformStartRequest request{
      "asset-1", "ardupilot-uav", VehicleTransport::UdpListener, 14560, {}, 57600};
  const PlatformRuntimeHandle handle{
      "asset-1", "ardupilot-uav", "e2c-managed-asset-1", "http://127.0.0.1:50061", 50061, 14560,
      false};

  const auto arguments = e2c::infrastructure::platform::DockerPlatformRuntime::containerArguments(
      definition, request, handle, "session-1", false);
  QVERIFY(arguments.contains("io.e2c.managed=true"));
  QVERIFY(arguments.contains("io.e2c.session=session-1"));
  QVERIFY(arguments.contains("127.0.0.1:50061:50051"));
  QVERIFY(arguments.contains("14560:14550/udp"));
  QVERIFY(arguments.contains("VEHICLE_CONNECTION=udpin://0.0.0.0:14550"));
  QCOMPARE(arguments.constLast(), QString("e2c/image:managed"));
}

void PlatformRuntimeTests::buildsLinuxSerialMapping() {
#ifdef Q_OS_LINUX
  using namespace e2c::application::platform;
  const PlatformDefinition definition{
      "ardupilot-uav",     "ArduPilot UAV", "uav", "service", "platforms/ardupilot",
      "e2c/image:managed", 50051,           14550, true,      true};
  const PlatformStartRequest request{"asset-serial", "ardupilot-uav", VehicleTransport::Serial, 0,
                                     "/dev/ttyUSB0", 115200};
  const PlatformRuntimeHandle handle{
      "asset-serial", "ardupilot-uav", "e2c-managed-serial", "http://127.0.0.1:50061", 50061, 0,
      false};
  const auto arguments = e2c::infrastructure::platform::DockerPlatformRuntime::containerArguments(
      definition, request, handle, "session-1", false);
  QVERIFY(arguments.contains("--device"));
  QVERIFY(arguments.contains("/dev/ttyUSB0:/dev/ttyUSB0"));
  QVERIFY(arguments.contains("VEHICLE_CONNECTION=serial:///dev/ttyUSB0:115200"));
#else
  QSKIP("Direct serial mapping is a Linux-only container feature.");
#endif
}

void PlatformRuntimeTests::buildsMacSerialRelayArguments() {
  using namespace e2c::application::platform;
  const PlatformStartRequest request{"asset-serial", "ardupilot-uav",    VehicleTransport::Serial,
                                     14570,          "/dev/tty.T10_000", 115200};
  const auto arguments = e2c::infrastructure::platform::DockerPlatformRuntime::mavproxyArguments(
      request, 14570, "/tmp/e2c-mavproxy-state");

  QCOMPARE(arguments.at(0), QString("--master=/dev/tty.T10_000,115200"));
  QCOMPARE(arguments.at(1), QString("--out=udp:127.0.0.1:14570"));
  QVERIFY(arguments.contains("--non-interactive"));
  QVERIFY(arguments.contains("--state-basedir=/tmp/e2c-mavproxy-state"));
}

QTEST_MAIN(PlatformRuntimeTests)
#include "PlatformRuntimeTests.moc"
