#include "ui/widgets/ActionButtonGroup.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QGridLayout>
#include <QPushButton>

namespace e2c::ui::widgets {

ActionButtonGroup::ActionButtonGroup(const std::vector<ActionSpec>& actions, int columnCount,
                                     QWidget* parent)
    : QWidget(parent) {
  const int safeColumnCount = columnCount > 0 ? columnCount : 1;

  auto* layout = new QGridLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setHorizontalSpacing(theme::kPanelContentSpacing);
  layout->setVerticalSpacing(theme::kPanelContentSpacing);

  for (int index = 0; index < safeColumnCount; ++index) {
    layout->setColumnStretch(index, 1);
  }

  for (int index = 0; index < static_cast<int>(actions.size()); ++index) {
    const auto& action = actions[index];
    auto* button = new QPushButton(action.label, this);
    button->setObjectName(QString("%1Button").arg(action.id));
    button->setEnabled(action.enabled);
    helpers::applyNativeButtonSizing(button);

    const int row = index / safeColumnCount;
    const int column = index % safeColumnCount;
    layout->addWidget(button, row, column);
    buttons_.push_back({action.id, button});
  }
}

QPushButton* ActionButtonGroup::button(const QString& id) const {
  for (const auto& [buttonId, button] : buttons_) {
    if (buttonId == id) {
      return button;
    }
  }

  return nullptr;
}

} // namespace e2c::ui::widgets
