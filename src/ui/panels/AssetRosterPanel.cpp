#include "ui/panels/AssetRosterPanel.h"

#include "domain/assets/AssetTypes.h"
#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"

#include <QtGlobal>
#include <QListWidgetItem>
#include <QString>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTabBar>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {
std::vector<models::AssetLink> seedAssets() {
  return {
      {"UAV-VARUNA", "uav", 4, "UDP", "127.0.0.1", 14550},
      {"AFIB-01", "usv", 5, "TCP", "192.168.10.50", 5760},
      {"AUV-BEL-01", "uuv", 6, "Serial", "COM3", 115200},
  };
}

QString assetTypeDisplayName(const QString& assetTypeId) {
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    if (QString::fromStdString(assetType.id) == assetTypeId) {
      return QString::fromStdString(assetType.displayName);
    }
  }

  return assetTypeId;
}

} // namespace

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  assets_ = seedAssets();

  setFixedWidth(300);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(theme::kPanelCompactPadding, theme::kPanelCompactPadding,
                             theme::kPanelCompactPadding, theme::kPanelCompactPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  auto* titleLabel = helpers::makeSectionHeading("Asset Roster", this);
  auto* rosterBox = new QGroupBox(this);
  rosterBox->setAccessibleName("Asset Roster");
  auto* rosterLayout = new QVBoxLayout(rosterBox);
  rosterLayout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                                   theme::kPanelContentPadding, theme::kPanelContentPadding);
  rosterLayout->setSpacing(theme::kPanelContentSpacing);

  auto* filterTabs = new QTabBar(rosterBox);
  filterTabs->setObjectName("assetFilterTabs");
  filterTabs->setDrawBase(false);
  filterTabs->setExpanding(false);
  filterTabs->setUsesScrollButtons(true);
  filterTabs->setElideMode(Qt::ElideRight);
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
  addAssetButton->setAutoDefault(false);
  addAssetButton->setDefault(false);
  addAssetButton->setFixedHeight(theme::kPrimaryButtonHeight);
#ifdef Q_OS_MAC
  addAssetButton->setAttribute(Qt::WA_MacNormalSize, true);
#endif

  connect(addAssetButton, &QPushButton::clicked, this, &AssetRosterPanel::addAssetRequested);

  layout->addWidget(titleLabel);
  layout->addWidget(rosterBox, 1);
  layout->addWidget(addAssetButton);

  filterTabs->setCurrentIndex(0);
  refreshAssetList();
}

void AssetRosterPanel::addAsset(const models::AssetLink& asset) {
  assets_.push_back(asset);
  refreshAssetList(currentFilterAssetTypeId_);
}

void AssetRosterPanel::refreshAssetList(const QString& assetTypeId) {
  if (assetList_ == nullptr) {
    return;
  }

  currentFilterAssetTypeId_ = assetTypeId;
  assetList_->clear();

  for (const auto& asset : assets_) {
    if (!assetTypeId.isEmpty() && asset.assetTypeId != assetTypeId) {
      continue;
    }

    auto* item = new QListWidgetItem(asset.callsign, assetList_);
    item->setToolTip(QString("%1 | %2 | SysID %3 | %4:%5")
                         .arg(assetTypeDisplayName(asset.assetTypeId), asset.linkType)
                         .arg(asset.sysId)
                         .arg(asset.targetIp)
                         .arg(asset.port));
  }
}
} // namespace e2c::ui::panels
