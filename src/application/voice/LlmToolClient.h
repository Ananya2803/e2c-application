#pragma once

#include "application/voice/VoiceToolTypes.h"

#include <QJsonArray>
#include <QString>
#include <QVector>

#include <functional>

class QObject;

namespace e2c::application::voice {

struct ChatMessage {
  QString role; // "system" | "user" | "assistant" | "tool"
  QString content;
  QVector<ToolCall> toolCalls; // populated on assistant messages that request tool use
  QString toolName;            // populated on "tool" role messages carrying a tool result
};

struct ChatResponse {
  bool ok = false;
  QString error;
  ChatMessage message;
};

// Chat-with-tools boundary implemented by infrastructure (OllamaChatClient). The callback is
// delivered on the context object's thread and skipped if the context is destroyed first.
class LlmToolClient {
public:
  virtual ~LlmToolClient() = default;

  virtual void chat(const QVector<ChatMessage>& messages, const QJsonArray& tools, QObject* context,
                    std::function<void(ChatResponse)> callback) = 0;
};

} // namespace e2c::application::voice
