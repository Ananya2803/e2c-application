#pragma once

#include "ui/models/AssetLink.h"

#include <QObject>
#include <QString>
#include <QWidget>
#include <vector>

class QListWidget;

namespace e2c::ui::panels {

class AssetRosterPanel : public QWidget {
  Q_OBJECT

public:
  explicit AssetRosterPanel(QWidget* parent = nullptr);

  void addAsset(const models::AssetLink& asset);

signals:
  void addAssetRequested();

private:
  void refreshAssetList(const QString& assetTypeId = QString());

  QListWidget* assetList_ = nullptr;
  QString currentFilterAssetTypeId_;
  std::vector<models::AssetLink> assets_;
};

} // namespace e2c::ui::panels
