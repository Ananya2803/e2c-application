#pragma once

#include <QJsonObject>
#include <QString>

namespace e2c::application::voice {

enum class ToolCriticality {
  Benign,
  SafetyCritical,
};

enum class VoiceSessionState {
  Idle,
  Recording,
  Transcribing,
  Thinking,
  AwaitingConfirmation,
  Executing,
  Error,
};

struct ToolCall {
  QString id;
  QString name;
  QJsonObject arguments;
};

struct ToolResult {
  QString callId;
  bool ok = false;
  QString text;
};

} // namespace e2c::application::voice
