#pragma once

#include <QObject>
#include <QWidget>

namespace e2c::ui::panels {

class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

signals:
  void addAssetRequested();
};

} // namespace e2c::ui::panels
