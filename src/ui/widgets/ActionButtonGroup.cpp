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
  layout_ = new QGridLayout(this);
  layout_->setContentsMargins(0, 0, 0, 0);
  layout_->setHorizontalSpacing(theme::kPanelContentSpacing);
  layout_->setVerticalSpacing(theme::kPanelContentSpacing);

  setActions(actions, columnCount);
}

void ActionButtonGroup::setActions(const std::vector<ActionSpec>& actions, int columnCount) {
  while (auto* item = layout_->takeAt(0)) {
    if (auto* widget = item->widget()) {
      delete widget;
    }

    delete item;
  }

  buttons_.clear();

  const int safeColumnCount = columnCount > 0 ? columnCount : 1;
  for (int index = 0; index < safeColumnCount; ++index) {
    layout_->setColumnStretch(index, 1);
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
    button->setMinimumHeight(theme::kCommandButtonMinHeight);
    connect(button, &QPushButton::clicked, this,
            [this, actionId = action.id]() { emit actionTriggered(actionId); });

    const int row = buttonIndex / safeColumnCount;
    const int column = buttonIndex % safeColumnCount;
    layout_->addWidget(button, row, column);
    buttons_.insert(action.id, button);
    ++buttonIndex;
  }
}

QPushButton* ActionButtonGroup::button(const QString& id) const {
  return buttons_.value(id, nullptr);
}

} // namespace e2c::ui::widgets
