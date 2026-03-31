#include "ui/panels/AssetRosterPanel.h"

#include "domain/assets/AssetTypes.h"

#include <QString>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QListWidget>
#include <QPushButton>
#include <QVBoxLayout>

namespace e2c::ui::panels {

AssetRosterPanel::AssetRosterPanel(QWidget* parent) : QWidget(parent) {
  setFixedWidth(300);

  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(8);

  auto* rosterBox = new QGroupBox("Asset Roster", this);
  auto* rosterLayout = new QVBoxLayout(rosterBox);

  auto* filterRow = new QHBoxLayout;
  filterRow->addWidget(new QPushButton("All", rosterBox));
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    filterRow->addWidget(new QPushButton(QString::fromStdString(assetType.displayName), rosterBox));
  }
  rosterLayout->addLayout(filterRow);

  auto* assetList = new QListWidget(rosterBox);
  assetList->addItem("UAV-VARUNA");
  assetList->addItem("AFIB-01");
  assetList->addItem("AUV-BEL-01");
  rosterLayout->addWidget(assetList, 1);

  auto* addAssetButton = new QPushButton("Add New Asset", this);
  addAssetButton->setObjectName("addAssetButton");

  connect(addAssetButton, &QPushButton::clicked, this, &AssetRosterPanel::addAssetRequested);

  layout->addWidget(rosterBox, 1);
  layout->addWidget(addAssetButton);
}

} // namespace e2c::ui::panels
