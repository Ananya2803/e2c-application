#include "ui/shell/TopBarWidget.h"

#include <QHBoxLayout>
#include <QLabel>
#include <QTabBar>

namespace e2c::ui::shell {

TopBarWidget::TopBarWidget(QWidget* parent) : QWidget(parent) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);

  auto* title = new QLabel("e2c", this);

  auto* views = new QTabBar(this);
  views->addTab("Fly View");
  views->addTab("Video View");
  views->addTab("Mission Planning");
  views->addTab("Replay View");
  views->setExpanding(false);
  views->setDrawBase(false);
  views->setCurrentIndex(0);

  auto* linkStatus = new QLabel("Link: disconnected", this);
  auto* clock = new QLabel("--:--:--", this);

  layout->addWidget(title);
  layout->addWidget(views);
  layout->addStretch();
  layout->addWidget(linkStatus);
  layout->addWidget(clock);
}

}  // namespace e2c::ui::shell
