#include "infrastructure/voice/OllamaChatClient.h"

#include "infrastructure/voice/OllamaMessageCodec.h"

#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrl>

#include <utility>

namespace e2c::infrastructure::voice {

using application::voice::ChatMessage;
using application::voice::ChatResponse;

OllamaChatClient::OllamaChatClient(const application::voice::VoiceSettings& settings,
                                   QObject* parent)
    : QObject(parent), settings_(settings) {}

void OllamaChatClient::chat(const QVector<ChatMessage>& messages, const QJsonArray& tools,
                            QObject* context, std::function<void(ChatResponse)> callback) {
  QUrl url(settings_.ollamaUrl());
  url.setPath("/api/chat");

  QNetworkRequest request(url);
  request.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
  request.setTransferTimeout(settings_.ollamaTimeoutMs());

  const QJsonObject body = buildChatRequest(settings_.ollamaModel(), messages, tools);
  auto* reply = network_.post(request, QJsonDocument(body).toJson(QJsonDocument::Compact));

  QObject::connect(reply, &QNetworkReply::finished, context != nullptr ? context : this,
                   [reply, callback = std::move(callback)]() {
                     reply->deleteLater();
                     const QByteArray responseBody = reply->readAll();
                     if (reply->error() != QNetworkReply::NoError) {
                       // Prefer Ollama's own error text (e.g. "model not found") over Qt's generic
                       // one.
                       ChatResponse response = parseChatResponse(responseBody);
                       response.ok = false;
                       if (response.error.isEmpty() || response.error.startsWith("Malformed")) {
                         response.error = reply->errorString();
                       }
                       callback(std::move(response));
                       return;
                     }
                     callback(parseChatResponse(responseBody));
                   });
}

void OllamaChatClient::listModels(
    const QString& baseUrl, QObject* context,
    std::function<void(bool ok, QStringList models, QString error)> callback) {
  QUrl url(baseUrl.trimmed());
  if (!url.isValid() || url.host().isEmpty()) {
    callback(false, {}, "Enter a valid Ollama URL first.");
    return;
  }
  url.setPath("/api/tags");

  QNetworkRequest request(url);
  request.setTransferTimeout(settings_.ollamaTimeoutMs());

  auto* reply = network_.get(request);
  QObject::connect(reply, &QNetworkReply::finished, context != nullptr ? context : this,
                   [reply, callback = std::move(callback)]() {
                     reply->deleteLater();
                     if (reply->error() != QNetworkReply::NoError) {
                       callback(false, {}, reply->errorString());
                       return;
                     }
                     callback(true, parseModelListResponse(reply->readAll()), {});
                   });
}

} // namespace e2c::infrastructure::voice
