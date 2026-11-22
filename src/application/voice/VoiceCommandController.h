#pragma once

#include "application/voice/AssetDirectory.h"
#include "application/voice/LlmToolClient.h"
#include "application/voice/SpeechTranscriber.h"
#include "application/voice/VoiceCommandDispatcher.h"
#include "application/voice/VoiceToolRegistry.h"
#include "application/voice/VoiceToolTypes.h"

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include <optional>
#include <utility>
#include <vector>

namespace e2c::application::voice {

// Orchestrates one voice/text command session: transcript -> LLM chat with tools -> sequential
// tool-call queue with an on-screen confirmation gate for safety-critical commands -> tool
// results fed back to the LLM for a final response. All slots and callbacks run on the thread
// that owns this object (the UI thread).
class VoiceCommandController : public QObject {
  Q_OBJECT

public:
  VoiceCommandController(SpeechTranscriber& transcriber, LlmToolClient& llm,
                         VoiceCommandDispatcher& dispatcher, AssetDirectory& assets,
                         const VoiceToolRegistry& registry, QObject* parent = nullptr);

  VoiceSessionState state() const {
    return state_;
  }
  bool isBusy() const;
  // An unattended confirmation auto-rejects after this delay (a forgotten pending "ARM" card
  // is itself a hazard). Zero or negative disables the timeout.
  void setConfirmationTimeoutSeconds(int seconds);

public slots:
  // Milestone-1 / accessibility path: run a session from typed text, skipping transcription.
  void submitTextCommand(const QString& text);
  void beginPttSession();
  void finishPttSession(std::vector<float> pcm16kMono);
  void cancelSession();
  void confirmToolCall(const QString& callId);
  void rejectToolCall(const QString& callId);

signals:
  void stateChanged(e2c::application::voice::VoiceSessionState state);
  void transcriptReady(const QString& text);
  void assistantMessage(const QString& text);
  void toolExecuted(const QString& summary, bool ok, const QString& message);
  void confirmationRequired(const QString& callId, const QString& summary);
  // The pending confirmation is no longer actionable (confirmed, rejected, timed out, or the
  // session was cancelled); the UI disables the matching card.
  void confirmationClosed(const QString& callId);
  void sessionFailed(const QString& error);
  // A vehicle command was accepted; the shell uses this to refresh telemetry views.
  void commandAccepted();

private:
  void setState(VoiceSessionState state);
  void startSession(const QString& utterance);
  void sendChat();
  void handleChatResponse(int sessionId, const ChatResponse& response);
  void processNextToolCall();
  void executeToolCall(const ToolCall& call);
  void finishToolCall(const ToolCall& call, const ToolResult& result);
  void shortCircuitRemaining(const QString& reason);
  void finishToolRound();
  void handleConfirmationTimeout();
  void closePendingConfirmation();
  void failSession(const QString& error);
  QString buildSystemPrompt() const;
  QSet<QString> connectedActionIds() const;
  QStringList knownCallsigns() const;

  SpeechTranscriber& transcriber_;
  LlmToolClient& llm_;
  VoiceCommandDispatcher& dispatcher_;
  AssetDirectory& assets_;
  const VoiceToolRegistry& registry_;

  VoiceSessionState state_ = VoiceSessionState::Idle;
  // Incremented on every new/cancelled session so stale async completions are ignored.
  int sessionId_ = 0;
  int chatRounds_ = 0;
  QVector<ChatMessage> conversation_;
  QVector<ToolCall> pendingCalls_;
  std::optional<ToolCall> awaitingConfirmation_;
  QVector<std::pair<ToolCall, ToolResult>> executed_;
  QTimer* confirmationTimer_ = nullptr;
  int confirmationTimeoutSeconds_ = 30;

  static constexpr int kMaxChatRounds = 3;
};

} // namespace e2c::application::voice
