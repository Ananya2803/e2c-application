#pragma once

#include <QString>
#include <QWidget>

#include <utility>
#include <vector>

class QPushButton;

namespace e2c::ui::widgets {

class ActionButtonGroup : public QWidget {
public:
  struct ActionSpec {
    QString id;
    QString label;
    bool enabled = true;
  };

  explicit ActionButtonGroup(const std::vector<ActionSpec>& actions, int columnCount,
                             QWidget* parent = nullptr);

  QPushButton* button(const QString& id) const;

private:
  std::vector<std::pair<QString, QPushButton*>> buttons_;
};

} // namespace e2c::ui::widgets
