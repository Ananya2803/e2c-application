#pragma once

#include <QObject>
#include <QWidget>

class QListWidget;

namespace e2c::ui::panels {

class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

signals:
  void addAssetRequested();

private:
  void refreshAssetList(const QString& assetTypeId = QString());

  QListWidget* assetList_ = nullptr;
};

} // namespace e2c::ui::panels
