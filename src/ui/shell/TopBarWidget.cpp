#include "ui/shell/TopBarWidget.h"

#include "ui/theme/UiTokens.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTabBar>
#include <QTime>
#include <QTimer>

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

  layout->addWidget(title);
  layout->addWidget(views_);
  layout->addStretch();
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

void TopBarWidget::updateClock() {
  if (clockLabel_ == nullptr) {
    return;
  }

  clockLabel_->setText(QTime::currentTime().toString("hh:mm:ss"));
}

} // namespace e2c::ui::shell
