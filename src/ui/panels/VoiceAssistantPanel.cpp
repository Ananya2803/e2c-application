#include "ui/panels/VoiceAssistantPanel.h"

#include "ui/theme/UiTokens.h"

#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QToolButton>
#include <QVBoxLayout>

namespace e2c::ui::panels {

using application::voice::VoiceSessionState;

VoiceAssistantPanel::VoiceAssistantPanel(QWidget* parent) : QWidget(parent) {
  setObjectName("voiceAssistantPanel");
  setMinimumWidth(kMinimumWidth);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding, theme::kPanelPadding,
                             theme::kPanelPadding);
  layout->setSpacing(theme::kPanelSpacing);

  auto* header = new QHBoxLayout();
  auto* titleLabel = new QLabel("Voice Assistant", this);
  QFont titleFont = titleLabel->font();
  titleFont.setBold(true);
  titleLabel->setFont(titleFont);
  stateLabel_ = new QLabel("Ready", this);
  stateLabel_->setObjectName("voiceStateLabel");
  playbackButton_ = new QToolButton(this);
  playbackButton_->setObjectName("voicePlaybackButton");
  playbackButton_->setText(QString::fromUtf8("🔊"));
  playbackButton_->setAutoRaise(true);
  playbackButton_->setEnabled(false);
  playbackButton_->setToolTip("Play the last recording (hear what the mic captured)");
  connect(playbackButton_, &QToolButton::clicked, this, &VoiceAssistantPanel::playbackRequested);

  auto* settingsButton = new QToolButton(this);
  settingsButton->setObjectName("voiceSettingsButton");
  settingsButton->setText(QString::fromUtf8("⚙"));
  settingsButton->setAutoRaise(true);
  settingsButton->setToolTip("Voice assistant settings");
  connect(settingsButton, &QToolButton::clicked, this, &VoiceAssistantPanel::settingsRequested);
  header->addWidget(titleLabel);
  header->addStretch();
  header->addWidget(stateLabel_);
  header->addWidget(playbackButton_);
  header->addWidget(settingsButton);
  layout->addLayout(header);

  scrollArea_ = new QScrollArea(this);
  scrollArea_->setWidgetResizable(true);
  scrollArea_->setFrameShape(QFrame::StyledPanel);
  auto* entriesHost = new QWidget(scrollArea_);
  entriesLayout_ = new QVBoxLayout(entriesHost);
  entriesLayout_->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                                     theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  entriesLayout_->setSpacing(theme::kCompactSpacing);
  entriesLayout_->addStretch();
  scrollArea_->setWidget(entriesHost);
  layout->addWidget(scrollArea_, 1);

  auto* inputRow = new QHBoxLayout();
  commandInput_ = new QLineEdit(this);
  commandInput_->setObjectName("voiceCommandInput");
  commandInput_->setPlaceholderText("Type a command…");
  sendButton_ = new QPushButton("Send", this);
  sendButton_->setObjectName("voiceSendButton");
  inputRow->addWidget(commandInput_, 1);
  inputRow->addWidget(sendButton_);
  layout->addLayout(inputRow);

  connect(commandInput_, &QLineEdit::returnPressed, this, &VoiceAssistantPanel::submitTypedCommand);
  connect(sendButton_, &QPushButton::clicked, this, &VoiceAssistantPanel::submitTypedCommand);

  // Keep the newest entry visible as the transcript grows.
  connect(scrollArea_->verticalScrollBar(), &QScrollBar::rangeChanged, this,
          [this](int, int max) { scrollArea_->verticalScrollBar()->setValue(max); });
}

void VoiceAssistantPanel::submitTypedCommand() {
  const QString text = commandInput_->text().trimmed();
  if (text.isEmpty()) {
    return;
  }
  commandInput_->clear();
  emit textCommandSubmitted(text);
}

QLabel* VoiceAssistantPanel::makeEntryLabel(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  label->setWordWrap(true);
  label->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return label;
}

void VoiceAssistantPanel::appendEntry(QWidget* entry) {
  entriesLayout_->insertWidget(entriesLayout_->count() - 1, entry);
}

void VoiceAssistantPanel::appendOperatorUtterance(const QString& text) {
  auto* label = makeEntryLabel(QString("You: %1").arg(text), this);
  QFont font = label->font();
  font.setBold(true);
  label->setFont(font);
  appendEntry(label);
}

void VoiceAssistantPanel::appendAssistantMessage(const QString& text) {
  appendEntry(makeEntryLabel(QString("Assistant: %1").arg(text), this));
}

void VoiceAssistantPanel::appendToolStatus(const QString& summary, bool ok,
                                           const QString& message) {
  const QString mark = ok ? QString::fromUtf8("✓") : QString::fromUtf8("✗");
  QString line = QString("%1 %2").arg(mark, summary);
  if (!message.isEmpty()) {
    line += QString(" — %1").arg(message);
  }
  auto* label = makeEntryLabel(line, this);
  label->setStyleSheet(ok ? "color: #4caf50;" : "color: #e57373;");
  appendEntry(label);
}

void VoiceAssistantPanel::appendError(const QString& error) {
  auto* label = makeEntryLabel(error, this);
  label->setStyleSheet("color: #e57373;");
  appendEntry(label);
}

void VoiceAssistantPanel::showConfirmation(const QString& callId, const QString& summary) {
  auto* card = new QFrame(this);
  card->setObjectName("voiceConfirmCard");
  card->setFrameShape(QFrame::StyledPanel);
  card->setStyleSheet("#voiceConfirmCard { border: 1px solid #64b5f6; border-radius: 4px; }");

  auto* cardLayout = new QVBoxLayout(card);
  cardLayout->setContentsMargins(theme::kPanelCompactPadding * 2, theme::kPanelCompactPadding * 2,
                                 theme::kPanelCompactPadding * 2, theme::kPanelCompactPadding * 2);
  cardLayout->setSpacing(theme::kCompactSpacing);
  cardLayout->addWidget(makeEntryLabel(QString("Confirm: %1").arg(summary), card));

  auto* buttonRow = new QHBoxLayout();
  auto* confirmButton = new QPushButton("Confirm", card);
  confirmButton->setObjectName("voiceConfirmButton");
  auto* rejectButton = new QPushButton("Reject", card);
  rejectButton->setObjectName("voiceRejectButton");
  buttonRow->addStretch();
  buttonRow->addWidget(rejectButton);
  buttonRow->addWidget(confirmButton);
  cardLayout->addLayout(buttonRow);

  connect(confirmButton, &QPushButton::clicked, this, [this, callId]() {
    resolveConfirmation(callId);
    emit confirmRequested(callId);
  });
  connect(rejectButton, &QPushButton::clicked, this, [this, callId]() {
    resolveConfirmation(callId);
    emit rejectRequested(callId);
  });

  confirmationCardsByCallId_.insert(callId, card);
  appendEntry(card);
}

void VoiceAssistantPanel::resolveConfirmation(const QString& callId) {
  auto* card = confirmationCardsByCallId_.take(callId);
  if (card == nullptr) {
    return;
  }
  for (auto* button : card->findChildren<QPushButton*>()) {
    button->setEnabled(false);
  }
}

void VoiceAssistantPanel::setPlaybackAvailable(bool available) {
  playbackButton_->setEnabled(available);
}

void VoiceAssistantPanel::setSessionState(VoiceSessionState state) {
  switch (state) {
  case VoiceSessionState::Idle:
    stateLabel_->setText("Ready");
    break;
  case VoiceSessionState::Recording:
    stateLabel_->setText("● Recording…");
    break;
  case VoiceSessionState::Transcribing:
    stateLabel_->setText("Transcribing…");
    break;
  case VoiceSessionState::Thinking:
    stateLabel_->setText("Thinking…");
    break;
  case VoiceSessionState::AwaitingConfirmation:
    stateLabel_->setText("Awaiting confirmation");
    break;
  case VoiceSessionState::Executing:
    stateLabel_->setText("Executing…");
    break;
  case VoiceSessionState::Error:
    stateLabel_->setText("Error");
    break;
  }
}

} // namespace e2c::ui::panels
