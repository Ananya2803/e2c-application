#include "ui/dialogs/AddAssetDialog.h"

#include "application/vehicle/VehicleCommandApi.h"
#include "application/vehicle/VehicleCommandSupport.h"
#include "domain/assets/AssetTypes.h"
#include "ui/helpers/AssetDisplay.h"

#include <QComboBox>
#include <QDialogButtonBox>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStringList>
#include <QVBoxLayout>

#include <utility>

namespace e2c::ui::dialogs {

namespace {

QFont makeScaledBoldFont(QFont font, qreal pointSizeDelta, int pixelSizeDelta) {
  font.setBold(true);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
  }

  return font;
}

QLabel* makeFieldLabel(const QString& text, QWidget* parent) {
  auto* label = new QLabel(text, parent);
  QSizePolicy sizePolicy = label->sizePolicy();
  sizePolicy.setVerticalPolicy(QSizePolicy::Fixed);
  label->setSizePolicy(sizePolicy);
  label->setContentsMargins(0, 0, 0, 2);
  return label;
}

bool isSrtUrl(const QString& value) {
  return value.trimmed().startsWith("srt://", Qt::CaseInsensitive);
}

QString unsupportedAssetTypeMessage(const QString& assetTypeId) {
  QStringList supportedTypes;
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    const QString id = QString::fromStdString(assetType.id);
    if (application::vehicle::hasVehicleCommandBackend(id)) {
      supportedTypes << QString::fromStdString(assetType.displayName);
    }
  }
  return QString("%1 assets have no vehicle command backend yet, so E2C cannot open a command "
                 "link to them. Supported asset types: %2.")
      .arg(helpers::assetTypeDisplayName(assetTypeId), supportedTypes.join(", "));
}

int getDefaultPortForLinkType(const QString& linkType) {
  if (linkType == "UDP") {
    return 14550;
  }

  if (linkType == "Serial") {
    return 115200;
  }

  return 50051;
}

bool isNetworkLinkType(const QString& linkType) {
  return linkType == "UDP" || linkType == "TCP";
}

int getMaximumPortForLinkType(const QString& linkType) {
  return linkType == "Serial" ? 921600 : 65535;
}

} // namespace

AddAssetDialog::AddAssetDialog(application::vehicle::VehicleCommandApi* vehicleCommandApi,
                               QWidget* parent,
                               QVector<application::platform::PlatformDefinition> managedPlatforms)
    : QDialog(parent), vehicleCommandApi_(vehicleCommandApi),
      managedPlatforms_(std::move(managedPlatforms)) {
  const auto& defaultAssetType = domain::assets::defaultAssetTypeDefinition();

  setWindowTitle("Add New Asset Link");
  setModal(true);
  setSizeGripEnabled(false);

  auto* rootLayout = new QVBoxLayout(this);
  rootLayout->setContentsMargins(24, 20, 24, 20);
  rootLayout->setSpacing(22);
  rootLayout->setSizeConstraint(QLayout::SetMinimumSize);

  auto* titleLabel = new QLabel("Add New Asset Link", this);
  titleLabel->setFont(makeScaledBoldFont(titleLabel->font(), 4.0, 4));
  rootLayout->addWidget(titleLabel);

  auto* divider = new QFrame(this);
  divider->setFrameShape(QFrame::HLine);
  divider->setFrameShadow(QFrame::Sunken);
  rootLayout->addWidget(divider);

  auto* assetSectionLabel = new QLabel("Asset Details", this);
  const QFont sectionFont = makeScaledBoldFont(assetSectionLabel->font(), 2.0, 2);
  assetSectionLabel->setFont(sectionFont);
  rootLayout->addWidget(assetSectionLabel);

  auto* callsignLabel = makeFieldLabel("Asset Callsign", this);
  callsignEdit_ = new QLineEdit(this);
  callsignEdit_->setObjectName("callsignEdit");
  callsignEdit_->setPlaceholderText(
      QString("e.g. %1").arg(QString::fromStdString(defaultAssetType.exampleCallsign)));
  callsignEdit_->setMinimumHeight(32);
  callsignEdit_->setClearButtonEnabled(true);

  auto* assetTypeLabel = makeFieldLabel("Asset Type", this);
  assetTypeCombo_ = new QComboBox(this);
  assetTypeCombo_->setObjectName("assetTypeCombo");
  for (const auto& assetType : domain::assets::assetTypeDefinitions()) {
    const QString assetTypeId = QString::fromStdString(assetType.id);
    const QString displayName = QString::fromStdString(assetType.displayName);
    if (application::vehicle::hasVehicleCommandBackend(assetTypeId)) {
      assetTypeCombo_->addItem(displayName, assetTypeId);
      continue;
    }
    // Listed for visibility but not selectable until a command backend exists for it.
    assetTypeCombo_->addItem(QString("%1 (not supported yet)").arg(displayName), assetTypeId);
    if (auto* model = qobject_cast<QStandardItemModel*>(assetTypeCombo_->model())) {
      if (auto* item = model->item(assetTypeCombo_->count() - 1)) {
        item->setEnabled(false);
        item->setToolTip(unsupportedAssetTypeMessage(assetTypeId));
      }
    }
  }
  assetTypeCombo_->setMinimumHeight(32);

  auto* sysIdLabel = makeFieldLabel("SysID", this);
  sysIdSpinBox_ = new QSpinBox(this);
  sysIdSpinBox_->setObjectName("sysIdSpinBox");
  sysIdSpinBox_->setRange(1, 255);
  sysIdSpinBox_->setValue(1);
  sysIdSpinBox_->setMinimumHeight(32);
  sysIdAvailabilityLabel_ = new QLabel(this);
  sysIdAvailabilityLabel_->setObjectName("sysIdAvailabilityLabel");
  sysIdAvailabilityLabel_->setStyleSheet("color: #ef4444;");
  sysIdAvailabilityLabel_->setVisible(false);

  auto* assetLayout = new QVBoxLayout;
  assetLayout->setContentsMargins(0, 0, 0, 0);
  assetLayout->setSpacing(12);
  assetLayout->addWidget(callsignLabel);
  assetLayout->addWidget(callsignEdit_);

  auto* assetTypeRow = new QGridLayout;
  assetTypeRow->setContentsMargins(0, 0, 0, 0);
  assetTypeRow->setHorizontalSpacing(18);
  assetTypeRow->setVerticalSpacing(12);
  assetTypeRow->setColumnStretch(0, 1);
  assetTypeRow->setColumnStretch(1, 1);
  assetTypeRow->addWidget(assetTypeLabel, 0, 0);
  assetTypeRow->addWidget(sysIdLabel, 0, 1);
  assetTypeRow->addWidget(assetTypeCombo_, 1, 0);
  assetTypeRow->addWidget(sysIdSpinBox_, 1, 1);
  assetTypeRow->addWidget(sysIdAvailabilityLabel_, 2, 1);
  assetLayout->addLayout(assetTypeRow);

  auto* connectionSectionLabel = new QLabel("Connection Settings", this);
  connectionSectionLabel->setFont(sectionFont);

  auto* connectionModeLabel = makeFieldLabel("Connection Mode", this);
  connectionModeCombo_ = new QComboBox(this);
  connectionModeCombo_->setObjectName("connectionModeCombo");
  connectionModeCombo_->addItem("Start local platform server", true);
  connectionModeCombo_->addItem("Connect to existing server", false);
  connectionModeCombo_->setMinimumHeight(32);

  managedConnectionWidget_ = new QWidget(this);
  auto* managedLayout = new QGridLayout(managedConnectionWidget_);
  managedLayout->setContentsMargins(0, 0, 0, 0);
  managedLayout->setHorizontalSpacing(16);
  managedLayout->setVerticalSpacing(8);
  managedLayout->setColumnStretch(0, 1);
  managedLayout->setColumnStretch(1, 1);

  auto* platformLabel = makeFieldLabel("Platform SDK", managedConnectionWidget_);
  platformCombo_ = new QComboBox(managedConnectionWidget_);
  platformCombo_->setObjectName("managedPlatformCombo");
  platformCombo_->setMinimumHeight(32);
  auto* vehicleTransportLabel = makeFieldLabel("Vehicle Link", managedConnectionWidget_);
  vehicleTransportCombo_ = new QComboBox(managedConnectionWidget_);
  vehicleTransportCombo_->setObjectName("vehicleTransportCombo");
  vehicleTransportCombo_->addItem("UDP listener", "udp");
  vehicleTransportCombo_->addItem("Serial", "serial");
  vehicleTransportCombo_->setMinimumHeight(32);
  auto* mavlinkPortLabel = makeFieldLabel("MAVLink UDP Port", managedConnectionWidget_);
  mavlinkPortSpinBox_ = new QSpinBox(managedConnectionWidget_);
  mavlinkPortSpinBox_->setObjectName("mavlinkPortSpinBox");
  mavlinkPortSpinBox_->setRange(1, 65535);
  mavlinkPortSpinBox_->setValue(14550);
  mavlinkPortSpinBox_->setMinimumHeight(32);
  auto* serialDeviceLabel = makeFieldLabel("Serial Device", managedConnectionWidget_);
  serialDeviceEdit_ = new QLineEdit(managedConnectionWidget_);
  serialDeviceEdit_->setObjectName("serialDeviceEdit");
#ifdef Q_OS_MAC
  serialDeviceEdit_->setPlaceholderText("/dev/tty.T10_000");
#else
  serialDeviceEdit_->setPlaceholderText("/dev/ttyUSB0");
#endif
  serialDeviceEdit_->setMinimumHeight(32);
  auto* serialBaudLabel = makeFieldLabel("Baud Rate", managedConnectionWidget_);
  serialBaudSpinBox_ = new QSpinBox(managedConnectionWidget_);
  serialBaudSpinBox_->setObjectName("serialBaudSpinBox");
  serialBaudSpinBox_->setRange(1200, 10000000);
  serialBaudSpinBox_->setValue(57600);
  serialBaudSpinBox_->setMinimumHeight(32);
  managedAvailabilityLabel_ = new QLabel(this);
  managedAvailabilityLabel_->setObjectName("managedAvailabilityLabel");
  managedAvailabilityLabel_->setWordWrap(true);

  managedLayout->addWidget(platformLabel, 0, 0);
  managedLayout->addWidget(vehicleTransportLabel, 0, 1);
  managedLayout->addWidget(platformCombo_, 1, 0);
  managedLayout->addWidget(vehicleTransportCombo_, 1, 1);
  managedLayout->addWidget(mavlinkPortLabel, 2, 0);
  managedLayout->addWidget(mavlinkPortSpinBox_, 3, 0, 1, 2);
  managedLayout->addWidget(serialDeviceLabel, 4, 0);
  managedLayout->addWidget(serialBaudLabel, 4, 1);
  managedLayout->addWidget(serialDeviceEdit_, 5, 0);
  managedLayout->addWidget(serialBaudSpinBox_, 5, 1);

  existingConnectionWidget_ = new QWidget(this);
  auto* connectionLayout = new QGridLayout(existingConnectionWidget_);
  connectionLayout->setContentsMargins(0, 0, 0, 0);
  connectionLayout->setHorizontalSpacing(16);
  connectionLayout->setVerticalSpacing(8);
  connectionLayout->setColumnStretch(0, 1);
  connectionLayout->setColumnStretch(1, 1);

  auto* linkTypeLabel = makeFieldLabel("Link Type", this);
  linkTypeCombo_ = new QComboBox(this);
  linkTypeCombo_->setObjectName("linkTypeCombo");
  linkTypeCombo_->addItems({"UDP", "TCP", "Serial"});
  linkTypeCombo_->setCurrentText("TCP");
  previousLinkType_ = linkTypeCombo_->currentText();
  linkTypeCombo_->setMinimumHeight(32);

  auto* targetIpLabel = makeFieldLabel("Target IP", this);
  targetIpEdit_ = new QLineEdit(this);
  targetIpEdit_->setObjectName("targetIpEdit");
  targetIpEdit_->setText("127.0.0.1");
  targetIpEdit_->setMinimumHeight(32);

  auto* portLabel = makeFieldLabel("Port", this);
  portSpinBox_ = new QSpinBox(this);
  portSpinBox_->setObjectName("portSpinBox");
  portSpinBox_->setRange(1, getMaximumPortForLinkType(linkTypeCombo_->currentText()));
  portSpinBox_->setValue(getDefaultPortForLinkType(linkTypeCombo_->currentText()));
  portSpinBox_->setMinimumHeight(32);
  portAvailabilityLabel_ = new QLabel(this);
  portAvailabilityLabel_->setObjectName("portAvailabilityLabel");
  portAvailabilityLabel_->setStyleSheet("color: #ef4444;");
  portAvailabilityLabel_->setVisible(false);

  connectionLayout->addWidget(linkTypeLabel, 0, 0);
  connectionLayout->addWidget(targetIpLabel, 0, 1);
  connectionLayout->addWidget(linkTypeCombo_, 1, 0);
  connectionLayout->addWidget(targetIpEdit_, 1, 1);
  connectionLayout->addWidget(portLabel, 2, 0);
  connectionLayout->addWidget(portSpinBox_, 3, 0, 1, 2);
  connectionLayout->addWidget(portAvailabilityLabel_, 4, 0, 1, 2);

  auto* videoSectionLabel = new QLabel("Video Feed", this);
  videoSectionLabel->setFont(sectionFont);

  auto* videoHelpLabel =
      new QLabel("Optional SRT feed for this asset. You can add or update it later "
                 "from the telemetry panel.",
                 this);
  videoHelpLabel->setWordWrap(true);

  auto* videoStreamUrlLabel = new QLabel("Video Stream URL (optional)", this);
  {
    QSizePolicy sizePolicy = videoStreamUrlLabel->sizePolicy();
    sizePolicy.setVerticalPolicy(QSizePolicy::Fixed);
    videoStreamUrlLabel->setSizePolicy(sizePolicy);
  }
  videoStreamUrlEdit_ = new QLineEdit(this);
  videoStreamUrlEdit_->setObjectName("videoStreamUrlEdit");
  videoStreamUrlEdit_->setPlaceholderText("srt://relay.example.com:9000?streamid=read:asset-01");
  videoStreamUrlEdit_->setMinimumHeight(32);
  videoStreamUrlEdit_->setClearButtonEnabled(true);

  rootLayout->addLayout(assetLayout);
  rootLayout->addSpacing(8);
  rootLayout->addWidget(connectionSectionLabel);
  rootLayout->addWidget(connectionModeLabel);
  rootLayout->addWidget(connectionModeCombo_);
  rootLayout->addWidget(managedConnectionWidget_);
  rootLayout->addWidget(existingConnectionWidget_);
  rootLayout->addWidget(managedAvailabilityLabel_);
  rootLayout->addSpacing(8);
  rootLayout->addWidget(videoSectionLabel);
  rootLayout->addWidget(videoHelpLabel);
  rootLayout->addWidget(videoStreamUrlLabel);
  rootLayout->addWidget(videoStreamUrlEdit_);
  rootLayout->addSpacing(8);
  rootLayout->addStretch();

  auto* buttonBox = new QDialogButtonBox(QDialogButtonBox::Cancel | QDialogButtonBox::Ok, this);
  buttonBox->setObjectName("addAssetButtonBox");
  connectButton_ = buttonBox->button(QDialogButtonBox::Ok);
  connectButton_->setText("Connect");
  buttonBox->button(QDialogButtonBox::Cancel)->setText("Cancel");
  buttonBox->setCenterButtons(false);

  connect(buttonBox, &QDialogButtonBox::accepted, this, &AddAssetDialog::accept);
  connect(buttonBox, &QDialogButtonBox::rejected, this, &QDialog::reject);
  connect(callsignEdit_, &QLineEdit::textChanged, this, &AddAssetDialog::updateAcceptButtonState);
  connect(sysIdSpinBox_, &QSpinBox::valueChanged, this, &AddAssetDialog::updateAcceptButtonState);
  connect(assetTypeCombo_, &QComboBox::currentIndexChanged, this, [this]() {
    refreshManagedPlatforms();
    updateConnectionModeUi();
    updateAcceptButtonState();
  });
  connect(connectionModeCombo_, &QComboBox::currentIndexChanged, this, [this]() {
    updateConnectionModeUi();
    updateAcceptButtonState();
  });
  connect(platformCombo_, &QComboBox::currentIndexChanged, this,
          &AddAssetDialog::updateAcceptButtonState);
  connect(vehicleTransportCombo_, &QComboBox::currentIndexChanged, this, [this]() {
    updateConnectionModeUi();
    updateAcceptButtonState();
  });
  connect(mavlinkPortSpinBox_, &QSpinBox::valueChanged, this, [this]() {
    updateConnectionModeUi();
    updateAcceptButtonState();
  });
  connect(serialDeviceEdit_, &QLineEdit::textChanged, this,
          &AddAssetDialog::updateAcceptButtonState);
  connect(serialBaudSpinBox_, &QSpinBox::valueChanged, this,
          &AddAssetDialog::updateAcceptButtonState);
  connect(linkTypeCombo_, &QComboBox::currentTextChanged, this, [this](const QString& linkType) {
    if (portSpinBox_ != nullptr) {
      // Serial uses this field as a baud rate, so a value only carries over between network
      // link types, and only when the user changed it from the previous link type's default.
      const bool keepUserValue =
          isNetworkLinkType(previousLinkType_) && isNetworkLinkType(linkType) &&
          portSpinBox_->value() != getDefaultPortForLinkType(previousLinkType_);
      portSpinBox_->setRange(1, getMaximumPortForLinkType(linkType));
      if (!keepUserValue) {
        portSpinBox_->setValue(getDefaultPortForLinkType(linkType));
      }
    }
    previousLinkType_ = linkType;
    updateAcceptButtonState();
  });
  connect(targetIpEdit_, &QLineEdit::textChanged, this, &AddAssetDialog::updateAcceptButtonState);
  connect(portSpinBox_, &QSpinBox::valueChanged, this, &AddAssetDialog::updateAcceptButtonState);
  connect(videoStreamUrlEdit_, &QLineEdit::textChanged, this,
          &AddAssetDialog::updateAcceptButtonState);

  auto* buttonRow = new QHBoxLayout;
  buttonRow->addStretch();
  buttonRow->addWidget(buttonBox);
  rootLayout->addLayout(buttonRow);

  const QSize dialogSize = sizeHint().expandedTo(QSize(640, 0));
  setMinimumSize(dialogSize);
  resize(dialogSize);

  refreshManagedPlatforms();
  updateConnectionModeUi();
  updateAcceptButtonState();
}

bool AddAssetDialog::usesManagedPlatform() const {
  return connectionModeCombo_ != nullptr && connectionModeCombo_->currentData().toBool() &&
         platformCombo_ != nullptr && !platformCombo_->currentData().toString().isEmpty();
}

QString AddAssetDialog::selectedPlatformId() const {
  return platformCombo_ != nullptr ? platformCombo_->currentData().toString() : QString();
}

application::platform::VehicleTransport AddAssetDialog::selectedVehicleTransport() const {
  return vehicleTransportCombo_ != nullptr &&
                 vehicleTransportCombo_->currentData().toString() == "serial"
             ? application::platform::VehicleTransport::Serial
             : application::platform::VehicleTransport::UdpListener;
}

int AddAssetDialog::mavlinkPort() const {
  return mavlinkPortSpinBox_ != nullptr ? mavlinkPortSpinBox_->value() : 14550;
}

QString AddAssetDialog::serialDevice() const {
  return serialDeviceEdit_ != nullptr ? serialDeviceEdit_->text().trimmed() : QString();
}

int AddAssetDialog::serialBaudRate() const {
  return serialBaudSpinBox_ != nullptr ? serialBaudSpinBox_->value() : 57600;
}

void AddAssetDialog::refreshManagedPlatforms() {
  if (platformCombo_ == nullptr || assetTypeCombo_ == nullptr) {
    return;
  }
  const QString previousId = platformCombo_->currentData().toString();
  const QString assetTypeId = assetTypeCombo_->currentData().toString();
  platformCombo_->clear();
  for (const auto& platform : managedPlatforms_) {
    if (platform.assetTypeId == assetTypeId) {
      platformCombo_->addItem(platform.displayName, platform.id);
    }
  }
  const int previousIndex = platformCombo_->findData(previousId);
  if (previousIndex >= 0) {
    platformCombo_->setCurrentIndex(previousIndex);
  }
  if (platformCombo_->count() == 0 && connectionModeCombo_ != nullptr) {
    connectionModeCombo_->setCurrentIndex(1);
  }
}

void AddAssetDialog::updateConnectionModeUi() {
  const bool managedAvailable = platformCombo_ != nullptr && platformCombo_->count() > 0;
  if (connectionModeCombo_ != nullptr && connectionModeCombo_->currentData().toBool() &&
      !managedAvailable) {
    connectionModeCombo_->setCurrentIndex(1);
  }
  const bool managed = usesManagedPlatform();
  if (managedConnectionWidget_ != nullptr) {
    managedConnectionWidget_->setVisible(managed);
  }
  if (existingConnectionWidget_ != nullptr) {
    existingConnectionWidget_->setVisible(!managed);
  }
  const bool serial =
      managed && selectedVehicleTransport() == application::platform::VehicleTransport::Serial;
  if (mavlinkPortSpinBox_ != nullptr) {
    mavlinkPortSpinBox_->setEnabled(!serial);
  }
  if (serialDeviceEdit_ != nullptr) {
    serialDeviceEdit_->setEnabled(serial);
  }
  if (serialBaudSpinBox_ != nullptr) {
    serialBaudSpinBox_->setEnabled(serial);
  }
  if (managedAvailabilityLabel_ != nullptr) {
    managedAvailabilityLabel_->setVisible(managed || !managedAvailable);
    if (!managedAvailable) {
      managedAvailabilityLabel_->setText(
          "No local SDK is installed for this asset type. Connect to an existing gRPC server.");
    } else if (unavailableMavlinkPorts_.contains(mavlinkPort())) {
      managedAvailabilityLabel_->setText(
          QString("MAVLink UDP port %1 is already assigned to another managed asset.")
              .arg(mavlinkPort()));
    } else if (serial) {
#ifdef Q_OS_MAC
      managedAvailabilityLabel_->setText(
          "E2C will install and run an isolated MAVProxy relay for this serial device.");
#else
      managedAvailabilityLabel_->setText(
          "The serial device will be mapped directly into the managed container.");
#endif
    } else {
      managedAvailabilityLabel_->setText(
          "E2C will build the SDK image, start its server, and connect automatically.");
    }
  }
  if (connectButton_ != nullptr) {
    connectButton_->setText(managed ? "Start & Connect" : "Connect");
  }
}

void AddAssetDialog::setUnavailableNetworkEndpoints(const QSet<QString>& endpoints) {
  unavailableNetworkEndpoints_ = endpoints;
  updateAcceptButtonState();
}

void AddAssetDialog::setUnavailableMavlinkPorts(const QSet<int>& ports) {
  unavailableMavlinkPorts_ = ports;
  if (mavlinkPortSpinBox_ != nullptr) {
    for (int candidate = 14550; candidate <= mavlinkPortSpinBox_->maximum(); ++candidate) {
      if (!unavailableMavlinkPorts_.contains(candidate)) {
        mavlinkPortSpinBox_->setValue(candidate);
        break;
      }
    }
  }
  updateConnectionModeUi();
  updateAcceptButtonState();
}

void AddAssetDialog::setUnavailableSysIds(const QSet<int>& sysIds) {
  unavailableSysIds_ = sysIds;
  if (sysIdSpinBox_ != nullptr) {
    for (int candidate = sysIdSpinBox_->minimum(); candidate <= sysIdSpinBox_->maximum();
         ++candidate) {
      if (!unavailableSysIds_.contains(candidate)) {
        sysIdSpinBox_->setValue(candidate);
        updateAcceptButtonState();
        return;
      }
    }
  }
  updateAcceptButtonState();
}

/**
 * @brief Assembles an AssetLink from the dialog's current input fields.
 *
 * Trims the callsign and target IP text. If a widget pointer is null, uses sensible defaults:
 * empty string for callsign, asset type, link type, and target IP; `1` for sysId; `50051` for port.
 *
 * @return models::AssetLink A structure with the following fields populated from the dialog:
 * - callsign: trimmed text from the callsign field or empty string if unavailable.
 * - assetType: current asset type id (as string) or empty string if unavailable.
 * - sysId: numeric SysID from the spin box or `1` if unavailable.
 * - linkType: current link type text or empty string if unavailable.
 * - targetIp: trimmed text from the target IP field or empty string if unavailable.
 * - port: numeric port from the spin box or `50051` if unavailable.
 */
models::AssetLink AddAssetDialog::assetLink() const {
  const bool managed = usesManagedPlatform();
  return {
      callsignEdit_ != nullptr ? callsignEdit_->text().trimmed() : QString(),
      assetTypeCombo_ != nullptr ? assetTypeCombo_->currentData().toString() : QString(),
      sysIdSpinBox_ != nullptr ? sysIdSpinBox_->value() : 1,
      managed ? QString("TCP")
              : (linkTypeCombo_ != nullptr ? linkTypeCombo_->currentText() : QString()),
      managed ? QString("127.0.0.1")
              : (targetIpEdit_ != nullptr ? targetIpEdit_->text().trimmed() : QString()),
      managed ? 50051
              : (portSpinBox_ != nullptr
                     ? portSpinBox_->value()
                     : getDefaultPortForLinkType(
                           linkTypeCombo_ != nullptr ? linkTypeCombo_->currentText() : QString())),
      QString(),
      videoStreamUrlEdit_ != nullptr ? videoStreamUrlEdit_->text().trimmed() : QString(),
  };
}

void AddAssetDialog::accept() {
  const auto asset = assetLink();
  const bool managed = usesManagedPlatform();
  if (asset.callsign.isEmpty()) {
    updateAcceptButtonState();
    return;
  }

  // Checked first, on every link, so an unsupported type is refused before MainWindow starts a
  // managed platform server or probes a TCP endpoint.
  if (!application::vehicle::hasVehicleCommandBackend(asset.assetTypeId)) {
    QMessageBox::warning(this, "Unsupported Asset Type",
                         unsupportedAssetTypeMessage(asset.assetTypeId));
    return;
  }

  if (unavailableSysIds_.contains(asset.sysId)) {
    QMessageBox::warning(
        this, "SysID Already in Use",
        QString("SysID %1 is already assigned to another asset. Choose a unique SysID.")
            .arg(asset.sysId));
    updateAcceptButtonState();
    return;
  }

  if (!managed && models::requiresTargetEndpoint(asset.linkType) && asset.targetIp.isEmpty()) {
    updateAcceptButtonState();
    return;
  }

  if (!managed && models::requiresTargetEndpoint(asset.linkType) &&
      unavailableNetworkEndpoints_.contains(models::networkEndpointKey(asset))) {
    QMessageBox::warning(this, "Endpoint Already in Use",
                         QString("Endpoint %1:%2 is already assigned to another asset.")
                             .arg(asset.targetIp)
                             .arg(asset.port));
    updateAcceptButtonState();
    return;
  }

  if (!asset.videoStreamUrl.isEmpty() && !isSrtUrl(asset.videoStreamUrl)) {
    QMessageBox::warning(this, "Invalid Stream Feed",
                         "The video stream feed must start with srt://");
    return;
  }

  if (managed && selectedPlatformId().isEmpty()) {
    QMessageBox::warning(this, "Platform Required", "Select a platform SDK to start.");
    return;
  }
  if (managed && unavailableMavlinkPorts_.contains(mavlinkPort())) {
    QMessageBox::warning(
        this, "MAVLink Port Already in Use",
        QString("MAVLink UDP port %1 is already assigned to another managed asset.")
            .arg(mavlinkPort()));
    return;
  }
  if (managed && selectedVehicleTransport() == application::platform::VehicleTransport::Serial &&
      serialDevice().isEmpty()) {
    QMessageBox::warning(this, "Serial Device Required", "Enter the serial device path.");
    return;
  }

  if (!managed && vehicleCommandApi_ != nullptr && asset.linkType != "TCP") {
    QMessageBox::warning(this, "Unsupported Link Type",
                         "QgRPC currently supports TCP vehicle endpoints only.");
    return;
  }

  if (!managed && vehicleCommandApi_ != nullptr) {
    const auto connectionResult =
        vehicleCommandApi_->connect(grpcEndpointForAsset(asset).toStdString());
    if (!connectionResult.accepted) {
      QMessageBox::warning(this, "Connection Failed",
                           QString::fromStdString(connectionResult.message));
      return;
    }
  }

  callsignEdit_->setText(asset.callsign);
  targetIpEdit_->setText(asset.targetIp);
  if (videoStreamUrlEdit_ != nullptr) {
    videoStreamUrlEdit_->setText(asset.videoStreamUrl);
  }
  QDialog::accept();
}

void AddAssetDialog::updateAcceptButtonState() {
  if (connectButton_ == nullptr) {
    return;
  }

  const auto asset = assetLink();
  const bool managed = usesManagedPlatform();
  const bool hasCallsign = !asset.callsign.isEmpty();
  const bool sysIdIsAvailable = !unavailableSysIds_.contains(asset.sysId);
  const bool hasRequiredTarget =
      managed || !models::requiresTargetEndpoint(asset.linkType) || !asset.targetIp.isEmpty();
  const bool hasValidOptionalStream =
      asset.videoStreamUrl.isEmpty() || isSrtUrl(asset.videoStreamUrl);
  const bool endpointIsAvailable =
      managed || !models::requiresTargetEndpoint(asset.linkType) ||
      !unavailableNetworkEndpoints_.contains(models::networkEndpointKey(asset));
  const bool managedConfigurationIsValid =
      !managed || (!selectedPlatformId().isEmpty() &&
                   (selectedVehicleTransport() != application::platform::VehicleTransport::Serial ||
                    !serialDevice().isEmpty()) &&
                   !unavailableMavlinkPorts_.contains(mavlinkPort()));

  if (portAvailabilityLabel_ != nullptr) {
    portAvailabilityLabel_->setText(
        endpointIsAvailable ? QString()
                            : QString("Endpoint %1:%2 is already assigned to another asset.")
                                  .arg(asset.targetIp)
                                  .arg(asset.port));
    portAvailabilityLabel_->setVisible(!endpointIsAvailable);
  }
  if (sysIdAvailabilityLabel_ != nullptr) {
    sysIdAvailabilityLabel_->setText(
        sysIdIsAvailable
            ? QString()
            : QString("SysID %1 is already assigned to another asset.").arg(asset.sysId));
    sysIdAvailabilityLabel_->setVisible(!sysIdIsAvailable);
  }

  connectButton_->setEnabled(hasCallsign && sysIdIsAvailable && hasRequiredTarget &&
                             hasValidOptionalStream && endpointIsAvailable &&
                             managedConfigurationIsValid);
}

} // namespace e2c::ui::dialogs
