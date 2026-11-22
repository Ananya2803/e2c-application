#pragma once

#include "application/platform/PlatformRuntimeApi.h"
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
                          QWidget* parent = nullptr,
                          QVector<application::platform::PlatformDefinition> managedPlatforms = {});

  models::AssetLink assetLink() const;
  bool usesManagedPlatform() const;
  QString selectedPlatformId() const;
  application::platform::VehicleTransport selectedVehicleTransport() const;
  int mavlinkPort() const;
  QString serialDevice() const;
  int serialBaudRate() const;
  void setUnavailableNetworkEndpoints(const QSet<QString>& endpoints);
  void setUnavailableMavlinkPorts(const QSet<int>& ports);
  void setUnavailableSysIds(const QSet<int>& sysIds);

protected:
  void accept() override;

private:
  void refreshManagedPlatforms();
  void updateConnectionModeUi();
  void updateAcceptButtonState();

  QLineEdit* callsignEdit_ = nullptr;
  QComboBox* assetTypeCombo_ = nullptr;
  QSpinBox* sysIdSpinBox_ = nullptr;
  QLabel* sysIdAvailabilityLabel_ = nullptr;
  QLineEdit* videoStreamUrlEdit_ = nullptr;
  QComboBox* connectionModeCombo_ = nullptr;
  QComboBox* platformCombo_ = nullptr;
  QComboBox* vehicleTransportCombo_ = nullptr;
  QSpinBox* mavlinkPortSpinBox_ = nullptr;
  QLineEdit* serialDeviceEdit_ = nullptr;
  QSpinBox* serialBaudSpinBox_ = nullptr;
  QLabel* managedAvailabilityLabel_ = nullptr;
  QWidget* managedConnectionWidget_ = nullptr;
  QWidget* existingConnectionWidget_ = nullptr;
  QComboBox* linkTypeCombo_ = nullptr;
  QString previousLinkType_;
  QLineEdit* targetIpEdit_ = nullptr;
  QSpinBox* portSpinBox_ = nullptr;
  QLabel* portAvailabilityLabel_ = nullptr;
  QPushButton* connectButton_ = nullptr;
  application::vehicle::VehicleCommandApi* vehicleCommandApi_ = nullptr;
  QSet<QString> unavailableNetworkEndpoints_;
  QSet<int> unavailableMavlinkPorts_;
  QSet<int> unavailableSysIds_;
  QVector<application::platform::PlatformDefinition> managedPlatforms_;
};

} // namespace e2c::ui::dialogs
