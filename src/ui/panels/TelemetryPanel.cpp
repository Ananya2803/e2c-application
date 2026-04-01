#include "ui/panels/TelemetryPanel.h"

#include "ui/theme/UiTokens.h"

#include <QLabel>
#include <QVBoxLayout>

namespace e2c::ui::panels {

TelemetryPanel::TelemetryPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                             theme::kPanelContentPadding, theme::kPanelContentPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* placeholder = new QLabel("Telemetry / PFD placeholder", this);
  placeholder->setAlignment(Qt::AlignCenter);

  layout->addWidget(placeholder, 1);
}

} // namespace e2c::ui::panels
