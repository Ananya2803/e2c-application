#include "ui/panels/AssetRosterPanel.h"

#include "domain/assets/AssetTypes.h"

#include <QString>
#include <string>
#include <vector>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QTabBar>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

struct AssetRosterEntry {
  QString callsign;
  QString assetTypeId;
};

const std::vector<AssetRosterEntry>& seedAssets() {
  static const std::vector<AssetRosterEntry> kAssets = {
      {"UAV-VARUNA", "uav"},
      {"AFIB-01", "usv"},
      {"AUV-BEL-01", "uuv"},
  };

  return kAssets;
}

} // namespace

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  setFixedWidth(300);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  auto* rosterBox = new QGroupBox("Asset Roster", this);
  auto* rosterLayout = new QVBoxLayout(rosterBox);

  auto* filterTabs = new QTabBar(rosterBox);
  filterTabs->setObjectName("assetFilterTabs");
  filterTabs->setDrawBase(false);
  filterTabs->setExpanding(false);
  filterTabs->addTab("All");
  filterTabs->setTabData(0, QString());

  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    const int tabIndex = filterTabs->addTab(QString::fromStdString(assetType.displayName));
    filterTabs->setTabData(tabIndex, QString::fromStdString(assetType.id));
  }

  connect(filterTabs, &QTabBar::currentChanged, this, [this, filterTabs](int index) {
    refreshAssetList(filterTabs->tabData(index).toString());
  });
  rosterLayout->addWidget(filterTabs);

  assetList_ = new QListWidget(rosterBox);
  assetList_->setObjectName("assetRosterList");
  rosterLayout->addWidget(assetList_, 1);

  auto* addAssetButton = new QPushButton("Add New Asset", this);
  addAssetButton->setObjectName("addAssetButton");

  connect(addAssetButton, &QPushButton::clicked, this, &AssetRosterPanel::addAssetRequested);

  layout->addWidget(rosterBox, 1);
  layout->addWidget(addAssetButton);

  filterTabs->setCurrentIndex(0);
  refreshAssetList();
}

void AssetRosterPanel::refreshAssetList(const QString& assetTypeId) {
  if (assetList_ == nullptr) {
    return;
  }

  assetList_->clear();

  for (const auto& asset : seedAssets()) {
    if (!assetTypeId.isEmpty() && asset.assetTypeId != assetTypeId) {
      continue;
    }

    assetList_->addItem(asset.callsign);
  }
}
} // namespace e2c::ui::panels
