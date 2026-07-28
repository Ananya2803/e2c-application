#include "ui/dialogs/CreateSwarmDialog.h"

#include "ui/helpers/AssetDisplay.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

namespace e2c::ui::dialogs {

CreateSwarmDialog::CreateSwarmDialog(std::vector<models::AssetLink> availableAssets,
                                     QWidget* parent)
    : QDialog(parent), assets_(std::move(availableAssets)) {
  setWindowTitle("Create Swarm Group");
  setMinimumWidth(440);

  auto* layout = new QVBoxLayout(this);
  auto* description = new QLabel(
      "Select at least three connected assets of the same type. An asset can belong to only one "
      "swarm group.",
      this);
  description->setWordWrap(true);
  layout->addWidget(description);

  auto* form = new QFormLayout;
  nameEdit_ = new QLineEdit(this);
  nameEdit_->setObjectName("swarmNameEdit");
  nameEdit_->setPlaceholderText("e.g. Survey Alpha");
  form->addRow("Group name", nameEdit_);
  layout->addLayout(form);

  assetList_ = new QListWidget(this);
  assetList_->setObjectName("swarmAssetList");
  for (int index = 0; index < static_cast<int>(assets_.size()); ++index) {
    const auto& asset = assets_[index];
    auto* item = new QListWidgetItem(
        QString("%1  ·  %2").arg(asset.callsign, helpers::assetTypeDisplayName(asset.assetTypeId)),
        assetList_);
    item->setData(Qt::UserRole, index);
    item->setData(Qt::UserRole + 1, asset.assetTypeId);
    item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
    item->setCheckState(Qt::Unchecked);
  }
  layout->addWidget(assetList_, 1);

  buttonBox_ = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, this);
  buttonBox_->button(QDialogButtonBox::Ok)->setText("Create Group");
  connect(buttonBox_, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(buttonBox_, &QDialogButtonBox::accepted, this, &CreateSwarmDialog::validateAndAccept);
  connect(assetList_, &QListWidget::itemChanged, this,
          [this](QListWidgetItem*) { updateAssetEligibility(); });
  layout->addWidget(buttonBox_);
}

domain::swarm::SwarmDefinition CreateSwarmDialog::definition() const {
  domain::swarm::SwarmDefinition value;
  value.name = nameEdit_->text().trimmed().toStdString();
  for (int row = 0; row < assetList_->count(); ++row) {
    const auto* item = assetList_->item(row);
    if (item->checkState() != Qt::Checked) {
      continue;
    }
    const auto& asset = assets_.at(item->data(Qt::UserRole).toInt());
    value.memberAssetIds.push_back(asset.id.toStdString());
    if (value.assetTypeId.empty()) {
      value.assetTypeId = asset.assetTypeId.toStdString();
    }
  }
  value.config = value.assetTypeId == "usv" ? domain::swarm::defaultUsvBoidsConfig()
                                            : domain::swarm::defaultUavBoidsConfig();
  return value;
}

void CreateSwarmDialog::updateAssetEligibility() {
  const QSignalBlocker blocker(assetList_);
  QString selectedType;
  for (int row = 0; row < assetList_->count(); ++row) {
    const auto* item = assetList_->item(row);
    if (item->checkState() == Qt::Checked) {
      selectedType = item->data(Qt::UserRole + 1).toString();
      break;
    }
  }

  for (int row = 0; row < assetList_->count(); ++row) {
    auto* item = assetList_->item(row);
    const bool compatible = selectedType.isEmpty() ||
                            item->data(Qt::UserRole + 1).toString() == selectedType ||
                            item->checkState() == Qt::Checked;
    item->setFlags(compatible ? item->flags() | Qt::ItemIsEnabled
                              : item->flags() & ~Qt::ItemIsEnabled);
  }
}

void CreateSwarmDialog::validateAndAccept() {
  const auto value = definition();
  if (value.name.empty()) {
    QMessageBox::warning(this, "Group Name Required", "Enter a name for the swarm group.");
    return;
  }
  if (value.memberAssetIds.size() < 3) {
    QMessageBox::warning(this, "More Members Required",
                         "Select at least three assets for the swarm group.");
    return;
  }
  accept();
}

} // namespace e2c::ui::dialogs
