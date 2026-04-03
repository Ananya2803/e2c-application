#pragma once

#include "ui/models/AssetLink.h"

#include <optional>
#include <QObject>
#include <QString>
#include <QWidget>
#include <vector>

class QListWidget;
class QTabBar;

namespace e2c::ui::panels {

class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

  void addAsset(const models::AssetLink& asset);
  std::optional<models::AssetLink> selectedAsset() const;

signals:
  void addAssetRequested();
  void selectedAssetChanged(const models::AssetLink& asset);
  void selectedAssetCleared();

private:
  void notifySelectionChanged();
  void refreshAssetList(const QString& assetTypeId = QString());
  void setSelectedAssetIndex(int assetIndex);

  QListWidget* assetList_ = nullptr;
  QTabBar* filterTabs_ = nullptr;
  QString currentFilterAssetTypeId_;
  std::vector<models::AssetLink> assets_;
  int selectedAssetIndex_ = -1;
};

} // namespace e2c::ui::panels
