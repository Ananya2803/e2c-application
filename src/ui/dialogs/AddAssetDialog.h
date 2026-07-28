#pragma once

#include "ui/models/AssetLink.h"

#include <QDialog>
#include <QSet>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace e2c::application::vehicle {
class VehicleCommandApi;
} // namespace e2c::application::vehicle

namespace e2c::ui::dialogs {

class AddAssetDialog : public QDialog {
  Q_OBJECT

public:
  explicit AddAssetDialog(application::vehicle::VehicleCommandApi* vehicleCommandApi = nullptr,
                          QWidget* parent = nullptr);

  models::AssetLink assetLink() const;
  void setUnavailableNetworkEndpoints(const QSet<QString>& endpoints);
  void setUnavailableSysIds(const QSet<int>& sysIds);

protected:
  void accept() override;

private:
  void updateAcceptButtonState();

  QLineEdit* callsignEdit_ = nullptr;
  QComboBox* assetTypeCombo_ = nullptr;
  QSpinBox* sysIdSpinBox_ = nullptr;
  QLabel* sysIdAvailabilityLabel_ = nullptr;
  QLineEdit* videoStreamUrlEdit_ = nullptr;
  QComboBox* linkTypeCombo_ = nullptr;
  QLineEdit* targetIpEdit_ = nullptr;
  QSpinBox* portSpinBox_ = nullptr;
  QLabel* portAvailabilityLabel_ = nullptr;
  QPushButton* connectButton_ = nullptr;
  application::vehicle::VehicleCommandApi* vehicleCommandApi_ = nullptr;
  QSet<QString> unavailableNetworkEndpoints_;
  QSet<int> unavailableSysIds_;
};

} // namespace e2c::ui::dialogs
