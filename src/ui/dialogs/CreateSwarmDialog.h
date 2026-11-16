#pragma once

#include "domain/swarm/Boids.h"
#include "ui/models/AssetLink.h"

#include <QDialog>

#include <vector>

class QDialogButtonBox;
class QLineEdit;
class QListWidget;

namespace e2c::ui::dialogs {

class CreateSwarmDialog : public QDialog {
  Q_OBJECT

public:
  explicit CreateSwarmDialog(std::vector<models::AssetLink> availableAssets,
                             QWidget* parent = nullptr);

  domain::swarm::SwarmDefinition definition() const;

private:
  void updateAssetEligibility();
  void validateAndAccept();

  std::vector<models::AssetLink> assets_;
  QLineEdit* nameEdit_ = nullptr;
  QListWidget* assetList_ = nullptr;
  QDialogButtonBox* buttonBox_ = nullptr;
};

} // namespace e2c::ui::dialogs
