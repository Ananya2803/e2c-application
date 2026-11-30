#include "ui/shell/TopBarWidget.h"

#include "ui/theme/Theme.h"
#include "ui/theme/UiTokens.h"

#include <QAction>
#include <QHBoxLayout>
#include <QLabel>
#include <QMenu>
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
  title->setObjectName("topBarTitle");
  auto* subtitle = new QLabel("GROUND CONTROL", this);
  subtitle->setObjectName("topBarSubtitle");

  views_ = new QTabBar(this);
  views_->setObjectName("topBarViews");
  addViewTab(views_, "Fly View", QString::fromLatin1(view_ids::kFlyView));
  addViewTab(views_, "Video View", QString::fromLatin1(view_ids::kVideoView));
#ifdef E2C_ENABLE_SENSOR_VIEW
  addViewTab(views_, "Sensor View", QString::fromLatin1(view_ids::kSensorView));
#endif
  addViewTab(views_, "Mission Planning", QString::fromLatin1(view_ids::kMissionPlanningView));
  addViewTab(views_, "Replay View", QString::fromLatin1(view_ids::kReplayView));
  views_->setExpanding(false);
  views_->setDrawBase(false);
  // The short workspace names always fit; never hide one behind scroll arrows.
  views_->setUsesScrollButtons(false);
  views_->setElideMode(Qt::ElideNone);
  views_->setCurrentIndex(0);
  connect(views_, &QTabBar::currentChanged, this,
          [this](int index) { emit currentViewChanged(views_->tabData(index).toString()); });

  linkStatusLabel_ = new QLabel("Link: disconnected", this);
  linkStatusLabel_->setObjectName("topBarLinkStatus");
  theme::setTone(linkStatusLabel_, theme::Tone::Offline);
  clockLabel_ = new QLabel(this);
  clockLabel_->setObjectName("topBarClock");

  micButton_ = new QToolButton(this);
  micButton_->setObjectName("voiceMicButton");
  micButton_->setText("Hold to talk");
  micButton_->setAutoRaise(true);
  setVoiceState(application::voice::VoiceSessionState::Idle);
  connect(micButton_, &QToolButton::pressed, this, &TopBarWidget::micPressed);
  connect(micButton_, &QToolButton::released, this, &TopBarWidget::micReleased);

  layout->addWidget(title);
  layout->addWidget(subtitle);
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

void TopBarWidget::setLinkStatus(const QString& statusText, bool connected) {
  if (linkStatusLabel_ == nullptr) {
    return;
  }

  linkStatusLabel_->setText(QString("Link: %1").arg(statusText));
  theme::setTone(linkStatusLabel_, connected ? theme::Tone::Nominal : theme::Tone::Offline);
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

void TopBarWidget::setVoicePanelAction(QAction* action) {
  if (action == nullptr || voicePanelButton_ != nullptr) {
    return;
  }

  voicePanelButton_ = new QToolButton(this);
  voicePanelButton_->setObjectName("voicePanelButton");
  voicePanelButton_->setDefaultAction(action);
  voicePanelButton_->setToolButtonStyle(Qt::ToolButtonTextOnly);
  voicePanelButton_->setToolTip("Show or hide the voice assistant");

  // Sit just before the mic button so both voice controls stay together.
  if (auto* row = qobject_cast<QHBoxLayout*>(layout()); row != nullptr) {
    row->insertWidget(row->indexOf(micButton_), voicePanelButton_);
  }
}

void TopBarWidget::setSettingsMenu(QMenu* menu) {
  if (menu == nullptr || settingsButton_ != nullptr) {
    return;
  }

  settingsButton_ = new QToolButton(this);
  settingsButton_->setObjectName("topBarSettingsButton");
  settingsButton_->setText(QString::fromUtf8("⚙"));
  settingsButton_->setToolTip("Settings");
  settingsButton_->setAccessibleName("Settings");
  settingsButton_->setMenu(menu);
  settingsButton_->setPopupMode(QToolButton::InstantPopup);
  layout()->addWidget(settingsButton_);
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
