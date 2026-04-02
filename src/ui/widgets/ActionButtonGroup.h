#pragma once

#include <QString>
#include <QHash>
#include <QWidget>

#include <vector>

class QGridLayout;
class QPushButton;

namespace e2c::ui::widgets {

class ActionButtonGroup : public QWidget {
  Q_OBJECT

public:
  struct ActionSpec {
    QString id;
    QString label;
    bool enabled = true;
  };

  explicit ActionButtonGroup(const std::vector<ActionSpec>& actions = {}, int columnCount = 1,
                             QWidget* parent = nullptr);

  QPushButton* button(const QString& id) const;
  void setActions(const std::vector<ActionSpec>& actions, int columnCount);

signals:
  void actionTriggered(const QString& actionId);

private:
  QGridLayout* layout_ = nullptr;
  QHash<QString, QPushButton*> buttons_;
};

} // namespace e2c::ui::widgets
