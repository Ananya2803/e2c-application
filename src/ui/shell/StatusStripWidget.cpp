#include "ui/shell/StatusStripWidget.h"

#include <QHBoxLayout>
#include <QLabel>

namespace e2c::ui::shell {

StatusStripWidget::StatusStripWidget(QWidget* parent) : QWidget(parent) {
  auto* layout = new QHBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(12);

  layout->addWidget(new QLabel("System nominal", this));
  layout->addWidget(new QLabel("Assets: 3", this));
  layout->addWidget(new QLabel("System initialization complete", this));
  layout->addStretch();
  layout->addWidget(new QLabel("e2c shell", this));
}

}  // namespace e2c::ui::shell
