#include "ui/panels/TelemetryPanel.h"

#include <QLabel>
#include <QVBoxLayout>

namespace e2c::ui::panels {

TelemetryPanel::TelemetryPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(12, 12, 12, 12);
  layout->setSpacing(10);

  auto* placeholder = new QLabel("Telemetry / PFD placeholder", this);
  placeholder->setAlignment(Qt::AlignCenter);

  layout->addWidget(placeholder, 1);
}

} // namespace e2c::ui::panels
