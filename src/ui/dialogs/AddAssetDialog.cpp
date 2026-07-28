#include "ui/dialogs/AddAssetDialog.h"

#include "application/vehicle/VehicleCommandApi.h"
#include "domain/assets/AssetTypes.h"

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
#include <QVBoxLayout>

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

int getDefaultPortForLinkType(const QString& linkType) {
  if (linkType == "UDP") {
    return 14550;
  }

  if (linkType == "Serial") {
    return 115200;
  }

  return 50051;
}

int getMaximumPortForLinkType(const QString& linkType) {
  return linkType == "Serial" ? 921600 : 65535;
}

QString grpcEndpointForAsset(const models::AssetLink& asset) {
  return QString("http://%1:%2").arg(asset.targetIp).arg(asset.port);
}

} // namespace

AddAssetDialog::AddAssetDialog(application::vehicle::VehicleCommandApi* vehicleCommandApi,
                               QWidget* parent)
    : QDialog(parent), vehicleCommandApi_(vehicleCommandApi) {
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
    assetTypeCombo_->addItem(QString::fromStdString(assetType.displayName),
                             QString::fromStdString(assetType.id));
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

  auto* connectionLayout = new QGridLayout;
  connectionLayout->setHorizontalSpacing(16);
  connectionLayout->setVerticalSpacing(8);
  connectionLayout->setColumnStretch(0, 1);
  connectionLayout->setColumnStretch(1, 1);

  auto* linkTypeLabel = makeFieldLabel("Link Type", this);
  linkTypeCombo_ = new QComboBox(this);
  linkTypeCombo_->setObjectName("linkTypeCombo");
  linkTypeCombo_->addItems({"UDP", "TCP", "Serial"});
  linkTypeCombo_->setCurrentText("TCP");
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
  rootLayout->addLayout(connectionLayout);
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
  connect(linkTypeCombo_, &QComboBox::currentTextChanged, this, [this](const QString& linkType) {
    if (portSpinBox_ != nullptr) {
      portSpinBox_->setRange(1, getMaximumPortForLinkType(linkType));
      portSpinBox_->setValue(getDefaultPortForLinkType(linkType));
    }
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

  updateAcceptButtonState();
}

void AddAssetDialog::setUnavailableNetworkEndpoints(const QSet<QString>& endpoints) {
  unavailableNetworkEndpoints_ = endpoints;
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
  return {
      callsignEdit_ != nullptr ? callsignEdit_->text().trimmed() : QString(),
      assetTypeCombo_ != nullptr ? assetTypeCombo_->currentData().toString() : QString(),
      sysIdSpinBox_ != nullptr ? sysIdSpinBox_->value() : 1,
      linkTypeCombo_ != nullptr ? linkTypeCombo_->currentText() : QString(),
      targetIpEdit_ != nullptr ? targetIpEdit_->text().trimmed() : QString(),
      portSpinBox_ != nullptr
          ? portSpinBox_->value()
          : getDefaultPortForLinkType(linkTypeCombo_ != nullptr ? linkTypeCombo_->currentText()
                                                                : QString()),
      QString(),
      videoStreamUrlEdit_ != nullptr ? videoStreamUrlEdit_->text().trimmed() : QString(),
  };
}

void AddAssetDialog::accept() {
  const auto asset = assetLink();
  if (asset.callsign.isEmpty()) {
    updateAcceptButtonState();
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

  if (models::requiresTargetEndpoint(asset.linkType) && asset.targetIp.isEmpty()) {
    updateAcceptButtonState();
    return;
  }

  if (models::requiresTargetEndpoint(asset.linkType) &&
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

  if (vehicleCommandApi_ != nullptr && asset.linkType != "TCP") {
    QMessageBox::warning(this, "Unsupported Link Type",
                         "QgRPC currently supports TCP vehicle endpoints only.");
    return;
  }

  if (vehicleCommandApi_ != nullptr) {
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
  const bool hasCallsign = !asset.callsign.isEmpty();
  const bool sysIdIsAvailable = !unavailableSysIds_.contains(asset.sysId);
  const bool hasRequiredTarget =
      !models::requiresTargetEndpoint(asset.linkType) || !asset.targetIp.isEmpty();
  const bool hasValidOptionalStream =
      asset.videoStreamUrl.isEmpty() || isSrtUrl(asset.videoStreamUrl);
  const bool endpointIsAvailable =
      !models::requiresTargetEndpoint(asset.linkType) ||
      !unavailableNetworkEndpoints_.contains(models::networkEndpointKey(asset));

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
                             hasValidOptionalStream && endpointIsAvailable);
}

} // namespace e2c::ui::dialogs
