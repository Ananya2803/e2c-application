#include "ui/widgets/ActionButtonGroup.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QDebug>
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

  int buttonIndex = 0;

  for (int index = 0; index < static_cast<int>(actions.size()); ++index) {
    const auto& action = actions[index];
    if (action.id.isEmpty()) {
      qWarning() << "ActionButtonGroup skipped action with empty id";
      continue;
    }

    if (buttons_.contains(action.id)) {
      qWarning() << "ActionButtonGroup skipped duplicate action id:" << action.id;
      continue;
    }

    auto* button = new QPushButton(action.label, this);
    button->setObjectName(QString("%1Button").arg(action.id));
    button->setEnabled(action.enabled);
    helpers::applyNativeButtonSizing(button);

    const int row = buttonIndex / safeColumnCount;
    const int column = buttonIndex % safeColumnCount;
    layout->addWidget(button, row, column);
    buttons_.insert(action.id, button);
    ++buttonIndex;
  }
}

QPushButton* ActionButtonGroup::button(const QString& id) const {
  return buttons_.value(id, nullptr);
}

} // namespace e2c::ui::widgets
