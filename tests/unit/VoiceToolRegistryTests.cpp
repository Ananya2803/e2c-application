#include "application/voice/VoiceToolCatalog.h"
#include "application/voice/VoiceToolRegistry.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QtTest/QtTest>

using e2c::application::voice::ToolCriticality;
using e2c::application::voice::VoiceToolRegistry;
using e2c::application::voice::registerVehicleTools;

namespace {

QSet<QString> uavActionIds() {
  return {"armSystem", "safe",  "startMission", "pauseMission", "resumeMission",
          "clearQueue", "setHere", "onMap",     "homeRtl",      "takeoff",
          "land",       "loiter",  "gotoLocation", "rtl"};
}

QSet<QString> usvActionIds() {
  return {"armSystem", "safe",  "startMission", "pauseMission", "resumeMission",
          "clearQueue", "setHere", "onMap",     "homeRtl",      "startPatrol",
          "holdStation", "gotoLocation", "rtb"};
}

QSet<QString> toolNames(const QJsonArray& toolsJson) {
  QSet<QString> names;
  for (const auto& entry : toolsJson) {
    names.insert(entry.toObject().value("function").toObject().value("name").toString());
  }
  return names;
}

} // namespace

class VoiceToolRegistryTests : public QObject {
  Q_OBJECT

private slots:
  void allRegisteredToolsHaveValidDefinitions();
  void criticalityMatchesSafetyClassification();
  void uavActionIdsExposeFlightTools();
  void usvActionIdsExcludeUavOnlyTools();
  void statusToolIsAlwaysAvailable();
  void ollamaToolsJsonUsesFunctionShape();
};

void VoiceToolRegistryTests::allRegisteredToolsHaveValidDefinitions() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  QVERIFY(!registry.tools().empty());
  QSet<QString> seenNames;
  for (const auto& tool : registry.tools()) {
    QVERIFY2(!tool.name.isEmpty(), "tool with empty name");
    QVERIFY2(!seenNames.contains(tool.name), qPrintable("duplicate tool: " + tool.name));
    seenNames.insert(tool.name);
    QVERIFY2(!tool.description.isEmpty(), qPrintable(tool.name + " missing description"));
    QVERIFY2(static_cast<bool>(tool.handler), qPrintable(tool.name + " missing handler"));
    QVERIFY2(static_cast<bool>(tool.summarize), qPrintable(tool.name + " missing summarizer"));
    QCOMPARE(tool.parameterSchema.value("type").toString(), QString("object"));
    QVERIFY2(tool.parameterSchema.contains("properties"),
             qPrintable(tool.name + " schema missing properties"));
  }
}

void VoiceToolRegistryTests::criticalityMatchesSafetyClassification() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  const QSet<QString> expectedCritical = {"arm_vehicle", "disarm_vehicle", "takeoff",
                                          "land",        "return_home",    "goto_location",
                                          "start_mission"};
  const QSet<QString> expectedBenign = {"hold_position", "pause_mission", "resume_mission",
                                        "get_vehicle_status"};

  for (const auto& tool : registry.tools()) {
    if (expectedCritical.contains(tool.name)) {
      QVERIFY2(tool.criticality == ToolCriticality::SafetyCritical,
               qPrintable(tool.name + " should be safety-critical"));
    } else if (expectedBenign.contains(tool.name)) {
      QVERIFY2(tool.criticality == ToolCriticality::Benign,
               qPrintable(tool.name + " should be benign"));
    } else {
      QFAIL(qPrintable("tool not classified in this test: " + tool.name));
    }
  }
  QCOMPARE(registry.tools().size(), static_cast<size_t>(expectedCritical.size()) +
                                        static_cast<size_t>(expectedBenign.size()));
}

void VoiceToolRegistryTests::uavActionIdsExposeFlightTools() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  const auto names = toolNames(registry.ollamaToolsJson(uavActionIds()));
  QVERIFY(names.contains("arm_vehicle"));
  QVERIFY(names.contains("takeoff"));
  QVERIFY(names.contains("land"));
  QVERIFY(names.contains("return_home"));
  QVERIFY(names.contains("hold_position"));
  QVERIFY(names.contains("goto_location"));
  QVERIFY(names.contains("start_mission"));
  QVERIFY(names.contains("get_vehicle_status"));
}

void VoiceToolRegistryTests::usvActionIdsExcludeUavOnlyTools() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  const auto names = toolNames(registry.ollamaToolsJson(usvActionIds()));
  QVERIFY(!names.contains("takeoff"));
  QVERIFY(!names.contains("land"));
  QVERIFY(names.contains("return_home"));   // via rtb
  QVERIFY(names.contains("hold_position")); // via holdStation
  QVERIFY(names.contains("start_mission")); // via startPatrol
  QVERIFY(names.contains("goto_location"));
}

void VoiceToolRegistryTests::statusToolIsAlwaysAvailable() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  const auto names = toolNames(registry.ollamaToolsJson({}));
  QCOMPARE(names.size(), 1);
  QVERIFY(names.contains("get_vehicle_status"));
}

void VoiceToolRegistryTests::ollamaToolsJsonUsesFunctionShape() {
  VoiceToolRegistry registry;
  registerVehicleTools(registry);

  const auto toolsJson = registry.ollamaToolsJson(uavActionIds());
  QVERIFY(!toolsJson.isEmpty());
  for (const auto& entry : toolsJson) {
    const auto object = entry.toObject();
    QCOMPARE(object.value("type").toString(), QString("function"));
    const auto function = object.value("function").toObject();
    QVERIFY(!function.value("name").toString().isEmpty());
    QVERIFY(!function.value("description").toString().isEmpty());
    QVERIFY(function.value("parameters").isObject());
  }
}

QTEST_MAIN(VoiceToolRegistryTests)
#include "VoiceToolRegistryTests.moc"
