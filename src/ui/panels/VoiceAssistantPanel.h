#pragma once

#include "application/voice/VoiceToolTypes.h"

#include <QHash>
#include <QString>
#include <QWidget>

class QFrame;
class QLabel;
class QLineEdit;
class QPushButton;
class QScrollArea;
class QToolButton;
class QVBoxLayout;

namespace e2c::ui::panels {

// Chat-style surface for the voice assistant: operator transcripts, assistant replies,
// per-command status lines, and inline confirmation cards for safety-critical commands.
// Also hosts a typed-command fallback row so the pipeline works without a microphone.
class VoiceAssistantPanel : public QWidget {
  Q_OBJECT

public:
  explicit VoiceAssistantPanel(QWidget* parent = nullptr);

  // Narrowest width that still fits the header and the command input row.
  static constexpr int kMinimumWidth = 240;

  void appendOperatorUtterance(const QString& text);
  void appendAssistantMessage(const QString& text);
  void appendToolStatus(const QString& summary, bool ok, const QString& message);
  void appendError(const QString& error);
  void showConfirmation(const QString& callId, const QString& summary);
  // Deactivates a pending confirmation card (confirmed, rejected, or timed out).
  void resolveConfirmation(const QString& callId);
  void setSessionState(application::voice::VoiceSessionState state);
  // Enables the debug playback button once a push-to-talk recording exists.
  void setPlaybackAvailable(bool available);

signals:
  void textCommandSubmitted(const QString& text);
  void confirmRequested(const QString& callId);
  void rejectRequested(const QString& callId);
  void settingsRequested();
  // Replay the last microphone capture for debugging what was actually heard.
  void playbackRequested();

private:
  void appendEntry(QWidget* entry);
  QLabel* makeEntryLabel(const QString& text, QWidget* parent);
  void submitTypedCommand();

  QLabel* stateLabel_ = nullptr;
  QToolButton* playbackButton_ = nullptr;
  QScrollArea* scrollArea_ = nullptr;
  QVBoxLayout* entriesLayout_ = nullptr;
  QLineEdit* commandInput_ = nullptr;
  QPushButton* sendButton_ = nullptr;
  QHash<QString, QFrame*> confirmationCardsByCallId_;
};

} // namespace e2c::ui::panels
