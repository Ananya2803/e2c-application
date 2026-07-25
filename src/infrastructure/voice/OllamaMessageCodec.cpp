#include "infrastructure/voice/OllamaMessageCodec.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonValue>
#include <QStringList>

namespace e2c::infrastructure::voice {

using application::voice::ChatMessage;
using application::voice::ChatResponse;
using application::voice::ToolCall;

QJsonObject buildChatRequest(const QString& model, const QVector<ChatMessage>& messages,
                             const QJsonArray& tools) {
  QJsonArray messagesJson;
  for (const auto& message : messages) {
    QJsonObject messageJson;
    messageJson.insert("role", message.role);
    messageJson.insert("content", message.content);
    if (!message.toolCalls.isEmpty()) {
      QJsonArray toolCallsJson;
      for (const auto& toolCall : message.toolCalls) {
        QJsonObject function;
        function.insert("name", toolCall.name);
        function.insert("arguments", toolCall.arguments);
        QJsonObject toolCallJson;
        toolCallJson.insert("function", function);
        toolCallsJson.append(toolCallJson);
      }
      messageJson.insert("tool_calls", toolCallsJson);
    }
    if (!message.toolName.isEmpty()) {
      messageJson.insert("tool_name", message.toolName);
    }
    messagesJson.append(messageJson);
  }

  QJsonObject request;
  request.insert("model", model);
  request.insert("messages", messagesJson);
  if (!tools.isEmpty()) {
    request.insert("tools", tools);
  }
  request.insert("stream", false);
  // Command parsing wants determinism, not creativity.
  QJsonObject options;
  options.insert("temperature", 0.0);
  request.insert("options", options);
  return request;
}

ChatResponse parseChatResponse(const QByteArray& body) {
  ChatResponse response;

  QJsonParseError parseError{};
  const QJsonDocument document = QJsonDocument::fromJson(body, &parseError);
  if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
    response.error = QString("Malformed response from Ollama: %1").arg(parseError.errorString());
    return response;
  }

  const QJsonObject root = document.object();
  if (root.contains("error")) {
    response.error = root.value("error").toString();
    if (response.error.isEmpty()) {
      response.error = "Ollama returned an unspecified error.";
    }
    return response;
  }

  const QJsonObject messageJson = root.value("message").toObject();
  response.message.role = messageJson.value("role").toString("assistant");
  response.message.content = messageJson.value("content").toString();

  int fallbackCallIndex = 0;
  for (const auto& toolCallValue : messageJson.value("tool_calls").toArray()) {
    const QJsonObject toolCallJson = toolCallValue.toObject();
    const QJsonObject function = toolCallJson.value("function").toObject();
    ToolCall toolCall;
    toolCall.id = toolCallJson.value("id").toString(
        QString("call-%1").arg(++fallbackCallIndex));
    toolCall.name = function.value("name").toString();
    toolCall.arguments = function.value("arguments").toObject();
    response.message.toolCalls.append(toolCall);
  }

  response.ok = true;
  return response;
}

QStringList parseModelListResponse(const QByteArray& body) {
  const QJsonDocument document = QJsonDocument::fromJson(body);
  QStringList models;
  for (const auto& modelValue : document.object().value("models").toArray()) {
    const QString name = modelValue.toObject().value("name").toString();
    if (!name.isEmpty()) {
      models.append(name);
    }
  }
  return models;
}

} // namespace e2c::infrastructure::voice
