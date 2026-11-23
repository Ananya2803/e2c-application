#include "ui/shell/TopBarWidget.h"

#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTabBar>
#include <QTime>
#include <QTimer>
#include <QToolButton>
#include <QVariant>

namespace e2c::ui::shell {

namespace {

void addViewTab(QTabBar* tabBar, const QString& label, const QString& workspaceId) {
  const int index = tabBar->addTab(label);
  tabBar->setTabData(index, workspaceId);
}

} // namespace

TopBarWidget::TopBarWidget(QWidget* parent) : QWidget(parent) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kTopBarSpacing);

  auto* title = new QLabel("E2C", this);

  views_ = new QTabBar(this);
  views_->setObjectName("topBarViews");
  addViewTab(views_, "Fly View", QString::fromLatin1(view_ids::kFlyView));
  addViewTab(views_, "Video View", QString::fromLatin1(view_ids::kVideoView));
  addViewTab(views_, "Mission Planning", QString::fromLatin1(view_ids::kMissionPlanningView));
  addViewTab(views_, "Replay View", QString::fromLatin1(view_ids::kReplayView));
  views_->setExpanding(false);
  views_->setDrawBase(false);
  views_->setCurrentIndex(0);
  connect(views_, &QTabBar::currentChanged, this,
          [this](int index) { emit currentViewChanged(views_->tabData(index).toString()); });

  linkStatusLabel_ = new QLabel("Link: disconnected", this);
  clockLabel_ = new QLabel(this);

  micButton_ = new QToolButton(this);
  micButton_->setObjectName("voiceMicButton");
  micButton_->setText(QString::fromUtf8("🎤"));
  micButton_->setAutoRaise(true);
  setVoiceState(application::voice::VoiceSessionState::Idle);
  connect(micButton_, &QToolButton::pressed, this, &TopBarWidget::micPressed);
  connect(micButton_, &QToolButton::released, this, &TopBarWidget::micReleased);

  layout->addWidget(title);
  layout->addWidget(views_);
  layout->addStretch();
  layout->addWidget(micButton_);
  layout->addWidget(linkStatusLabel_);
  layout->addWidget(clockLabel_);

  auto* timer = new QTimer(this);
  timer->setInterval(1000);

  connect(timer, &QTimer::timeout, this, [this]() { updateClock(); });

  updateClock();
  timer->start();
}

void TopBarWidget::setLinkStatus(const QString& statusText) {
  if (linkStatusLabel_ == nullptr) {
    return;
  }

  linkStatusLabel_->setText(QString("Link: %1").arg(statusText));
}

void TopBarWidget::setVoiceState(application::voice::VoiceSessionState state) {
  if (micButton_ == nullptr) {
    return;
  }

  using application::voice::VoiceSessionState;
  // The app stylesheet colours each state from the theme tokens.
  QString styleState;
  switch (state) {
  case VoiceSessionState::Idle:
    break;
  case VoiceSessionState::Recording:
    styleState = "recording";
    break;
  case VoiceSessionState::Transcribing:
  case VoiceSessionState::Thinking:
    styleState = "busy";
    break;
  case VoiceSessionState::AwaitingConfirmation:
    styleState = "confirm";
    break;
  case VoiceSessionState::Executing:
    styleState = "executing";
    break;
  case VoiceSessionState::Error:
    styleState = "error";
    break;
  }
  theme::setStyleProperty(micButton_, "voiceState",
                          styleState.isEmpty() ? QVariant() : QVariant(styleState));
  updateMicTooltip();
}

void TopBarWidget::setVoiceHotkeyName(const QString& hotkeyName) {
  voiceHotkeyName_ = hotkeyName;
  updateMicTooltip();
}

void TopBarWidget::updateMicTooltip() {
  if (micButton_ == nullptr) {
    return;
  }
  QString tooltip = "Hold to talk";
  if (!voiceHotkeyName_.isEmpty()) {
    tooltip += QString(" (%1)").arg(voiceHotkeyName_);
  }
  micButton_->setToolTip(tooltip);
}

void TopBarWidget::updateClock() {
  if (clockLabel_ == nullptr) {
    return;
  }

  clockLabel_->setText(QTime::currentTime().toString("hh:mm:ss"));
}

} // namespace e2c::ui::shell
