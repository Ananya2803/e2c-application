#pragma once

#include "application/voice/LlmToolClient.h"

#include <QByteArray>
#include <QJsonArray>
#include <QJsonObject>
#include <QString>
#include <QVector>

namespace e2c::infrastructure::voice {

// Pure request/response translation for Ollama's POST /api/chat, split out from the HTTP
// client so it is unit-testable without a server.
QJsonObject buildChatRequest(const QString& model,
                             const QVector<application::voice::ChatMessage>& messages,
                             const QJsonArray& tools);

// Handles success payloads, Ollama {"error": ...} payloads, and malformed JSON. Note that
// Ollama returns tool_calls[].function.arguments as a JSON object (unlike OpenAI's string).
application::voice::ChatResponse parseChatResponse(const QByteArray& body);

// Extracts model names from GET /api/tags. Returns an empty list for malformed payloads.
QStringList parseModelListResponse(const QByteArray& body);

} // namespace e2c::infrastructure::voice
