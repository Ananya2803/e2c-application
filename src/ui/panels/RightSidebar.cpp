#include "ui/panels/RightSidebar.h"

#include "ui/panels/ControlPanel.h"
#include "ui/panels/TelemetryPanel.h"
#include "ui/theme/UiTokens.h"

#include <QTabWidget>
#include <QVBoxLayout>

namespace e2c::ui::panels {

RightSidebar::RightSidebar(QWidget* parent) : QWidget(parent) {
  setFixedWidth(360);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kZeroSpacing);

  auto* tabs = new QTabWidget(this);
  tabs->addTab(new ControlPanel(tabs), "Control");
  tabs->addTab(new TelemetryPanel(tabs), "Telemetry");

  layout->addWidget(tabs);
}

} // namespace e2c::ui::panels
