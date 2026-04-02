#include "ui/shell/TopBarWidget.h"

#include "ui/theme/UiTokens.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTabBar>
#include <QTime>
#include <QTimer>

namespace e2c::ui::shell {

TopBarWidget::TopBarWidget(QWidget* parent) : QWidget(parent) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(theme::kTopBarSpacing);

  auto* title = new QLabel("E2C", this);

  views_ = new QTabBar(this);
  views_->setObjectName("topBarViews");
  views_->addTab("Fly View");
  views_->addTab("Video View");
  views_->addTab("Mission Planning");
  views_->addTab("Replay View");
  views_->setExpanding(false);
  views_->setDrawBase(false);
  views_->setCurrentIndex(0);
  connect(views_, &QTabBar::currentChanged, this, &TopBarWidget::currentViewChanged);

  auto* linkStatus = new QLabel("Link: disconnected", this);
  clockLabel_ = new QLabel(this);

  layout->addWidget(title);
  layout->addWidget(views_);
  layout->addStretch();
  layout->addWidget(linkStatus);
  layout->addWidget(clockLabel_);

  auto* timer = new QTimer(this);
  timer->setInterval(1000);

  connect(timer, &QTimer::timeout, this, [this]() { updateClock(); });

  updateClock();
  timer->start();
}

void TopBarWidget::updateClock() {
  if (clockLabel_ == nullptr) {
    return;
  }

  clockLabel_->setText(QTime::currentTime().toString("hh:mm:ss"));
}

} // namespace e2c::ui::shell
