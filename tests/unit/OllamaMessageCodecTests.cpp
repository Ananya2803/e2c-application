#include "infrastructure/voice/OllamaMessageCodec.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QtTest/QtTest>

using e2c::application::voice::ChatMessage;
using e2c::infrastructure::voice::buildChatRequest;
using e2c::infrastructure::voice::parseChatResponse;

class OllamaMessageCodecTests : public QObject {
  Q_OBJECT

private slots:
  void buildRequestIncludesModelMessagesAndTools();
  void buildRequestSerializesAssistantToolCalls();
  void buildRequestSerializesToolResultMessages();
  void parseResponseExtractsContent();
  void parseResponseExtractsToolCallsWithObjectArguments();
  void parseResponseGeneratesFallbackCallIds();
  void parseResponseSurfacesOllamaError();
  void parseResponseRejectsMalformedJson();
  void parseModelListExtractsNames();
  void parseModelListToleratesMalformedPayloads();
};

void OllamaMessageCodecTests::buildRequestIncludesModelMessagesAndTools() {
  QJsonArray tools;
  tools.append(QJsonObject{{"type", "function"}});

  const auto request = buildChatRequest(
      "qwen2.5:7b-instruct",
      {{"system", "You are a GCS.", {}, {}}, {"user", "arm falcon one", {}, {}}}, tools);

  QCOMPARE(request.value("model").toString(), QString("qwen2.5:7b-instruct"));
  QCOMPARE(request.value("stream").toBool(true), false);
  QCOMPARE(request.value("tools").toArray().size(), 1);
  const auto messages = request.value("messages").toArray();
  QCOMPARE(messages.size(), 2);
  QCOMPARE(messages.at(0).toObject().value("role").toString(), QString("system"));
  QCOMPARE(messages.at(1).toObject().value("content").toString(), QString("arm falcon one"));
}

void OllamaMessageCodecTests::buildRequestSerializesAssistantToolCalls() {
  ChatMessage assistant;
  assistant.role = "assistant";
  assistant.toolCalls.append({"call-1", "takeoff", QJsonObject{{"altitude_meters", 25.0}}});

  const auto request = buildChatRequest("m", {assistant}, {});

  const auto messageJson = request.value("messages").toArray().at(0).toObject();
  const auto toolCalls = messageJson.value("tool_calls").toArray();
  QCOMPARE(toolCalls.size(), 1);
  const auto function = toolCalls.at(0).toObject().value("function").toObject();
  QCOMPARE(function.value("name").toString(), QString("takeoff"));
  QCOMPARE(function.value("arguments").toObject().value("altitude_meters").toDouble(), 25.0);
}

void OllamaMessageCodecTests::buildRequestSerializesToolResultMessages() {
  const auto request = buildChatRequest("m", {{"tool", "Success: armed", {}, "arm_vehicle"}}, {});

  const auto messageJson = request.value("messages").toArray().at(0).toObject();
  QCOMPARE(messageJson.value("role").toString(), QString("tool"));
  QCOMPARE(messageJson.value("content").toString(), QString("Success: armed"));
  QCOMPARE(messageJson.value("tool_name").toString(), QString("arm_vehicle"));
}

void OllamaMessageCodecTests::parseResponseExtractsContent() {
  const auto response = parseChatResponse(
      R"({"message":{"role":"assistant","content":"Falcon-1 is armed."},"done":true})");

  QVERIFY(response.ok);
  QCOMPARE(response.message.role, QString("assistant"));
  QCOMPARE(response.message.content, QString("Falcon-1 is armed."));
  QVERIFY(response.message.toolCalls.isEmpty());
}

void OllamaMessageCodecTests::parseResponseExtractsToolCallsWithObjectArguments() {
  const auto response = parseChatResponse(
      R"({"message":{"role":"assistant","content":"","tool_calls":[)"
      R"({"function":{"name":"takeoff","arguments":{"altitude_meters":20,"callsign":"FALCON-1"}}})"
      R"(]}})");

  QVERIFY(response.ok);
  QCOMPARE(response.message.toolCalls.size(), 1);
  const auto& call = response.message.toolCalls.first();
  QCOMPARE(call.name, QString("takeoff"));
  QCOMPARE(call.arguments.value("altitude_meters").toDouble(), 20.0);
  QCOMPARE(call.arguments.value("callsign").toString(), QString("FALCON-1"));
}

void OllamaMessageCodecTests::parseResponseGeneratesFallbackCallIds() {
  const auto response =
      parseChatResponse(R"({"message":{"role":"assistant","content":"","tool_calls":[)"
                        R"({"function":{"name":"arm_vehicle","arguments":{}}},)"
                        R"({"function":{"name":"takeoff","arguments":{"altitude_meters":10}}})"
                        R"(]}})");

  QVERIFY(response.ok);
  QCOMPARE(response.message.toolCalls.size(), 2);
  QVERIFY(!response.message.toolCalls.at(0).id.isEmpty());
  QVERIFY(response.message.toolCalls.at(0).id != response.message.toolCalls.at(1).id);
}

void OllamaMessageCodecTests::parseResponseSurfacesOllamaError() {
  const auto response = parseChatResponse(R"({"error":"model 'nope' not found"})");

  QVERIFY(!response.ok);
  QCOMPARE(response.error, QString("model 'nope' not found"));
}

void OllamaMessageCodecTests::parseResponseRejectsMalformedJson() {
  const auto response = parseChatResponse("<html>502 Bad Gateway</html>");

  QVERIFY(!response.ok);
  QVERIFY(response.error.contains("Malformed"));
}

void OllamaMessageCodecTests::parseModelListExtractsNames() {
  const auto models = e2c::infrastructure::voice::parseModelListResponse(
      R"({"models":[{"name":"qwen2.5:7b-instruct","size":4683087332},)"
      R"({"name":"llama3.1:8b"},{"size":123}]})");

  QCOMPARE(models, QStringList({"qwen2.5:7b-instruct", "llama3.1:8b"}));
}

void OllamaMessageCodecTests::parseModelListToleratesMalformedPayloads() {
  using e2c::infrastructure::voice::parseModelListResponse;
  QVERIFY(parseModelListResponse("<html>502</html>").isEmpty());
  QVERIFY(parseModelListResponse(R"({"models":"nope"})").isEmpty());
  QVERIFY(parseModelListResponse("{}").isEmpty());
}

QTEST_MAIN(OllamaMessageCodecTests)
#include "OllamaMessageCodecTests.moc"
