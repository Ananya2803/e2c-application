#include "ui/panels/TelemetryPanel.h"

#include <QLabel>
#include <QVBoxLayout>

namespace e2c::ui::panels {

TelemetryPanel::TelemetryPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(8, 8, 8, 8);

  auto* placeholder = new QLabel("Telemetry / PFD placeholder", this);
  placeholder->setAlignment(Qt::AlignCenter);

  layout->addWidget(placeholder, 1);
}

}  // namespace e2c::ui::panels
