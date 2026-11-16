#pragma once

#include "application/voice/LlmToolClient.h"
#include "application/voice/VoiceSettings.h"

#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>

namespace e2c::infrastructure::voice {

// LlmToolClient over Ollama's HTTP chat API. Must live on (and be called from) the UI thread;
// completion is delivered on the context object's thread via the reply's finished signal.
class OllamaChatClient : public QObject, public application::voice::LlmToolClient {
  Q_OBJECT

public:
  explicit OllamaChatClient(const application::voice::VoiceSettings& settings,
                            QObject* parent = nullptr);

  void chat(const QVector<application::voice::ChatMessage>& messages, const QJsonArray& tools,
            QObject* context,
            std::function<void(application::voice::ChatResponse)> callback) override;

  // Fetches the model names available on `baseUrl` (GET /api/tags). Takes the URL explicitly
  // so the settings dialog can probe an address before it is saved.
  void listModels(const QString& baseUrl, QObject* context,
                  std::function<void(bool ok, QStringList models, QString error)> callback);

private:
  const application::voice::VoiceSettings& settings_;
  QNetworkAccessManager network_;
};

} // namespace e2c::infrastructure::voice
