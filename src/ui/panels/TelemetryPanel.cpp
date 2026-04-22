#include "ui/panels/TelemetryPanel.h"

#include "ui/helpers/WidgetStyling.h"
#include "ui/theme/UiTokens.h"
#include "ui/widgets/VideoFeedSurface.h"

#include <QDateTime>
#include <QFont>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QTimeZone>
#include <QVBoxLayout>

namespace e2c::ui::panels {

namespace {

void increaseFontSize(QFont& font, qreal pointSizeDelta, int pixelSizeDelta) {
  if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + pixelSizeDelta);
    return;
  }

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  }
}

QFont makeScaledFont(const QWidget* widget, qreal pointSizeDelta, bool bold) {
  QFont font = widget != nullptr ? widget->font() : QFont();
  font.setBold(bold);

  if (font.pointSizeF() > 0.0) {
    font.setPointSizeF(font.pointSizeF() + pointSizeDelta);
  } else if (font.pixelSize() > 0) {
    font.setPixelSize(font.pixelSize() + static_cast<int>(pointSizeDelta));
  }

  return font;
}

QFont makeTelemetryHeadingFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 1.0, true);
  return font;
}

QFont makeTelemetryValueFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 7.0, true);
  return font;
}

QFont makeTelemetryUnitFont(const QWidget* widget) {
  QFont font = makeScaledFont(widget, 1.0, false);
  font.setBold(true);
  return font;
}

QFrame* makeMetricCard(const QString& title, const QString& value, const QString& unit,
                       QLabel** valueLabelOut, QWidget* parent) {
  auto* card = new QFrame(parent);
  card->setFrameShape(QFrame::StyledPanel);
  card->setFrameShadow(QFrame::Plain);
  card->setLineWidth(1);
  card->setMinimumHeight(102);

  auto* layout = new QVBoxLayout(card);
  layout->setContentsMargins(20, 18, 20, 18);
  layout->setSpacing(10);

  auto* titleLabel = new QLabel(title, card);
  titleLabel->setFont(makeTelemetryHeadingFont(titleLabel));

  auto* valueRow = new QHBoxLayout;
  valueRow->setSpacing(6);
  valueRow->setContentsMargins(0, 0, 0, 0);

  auto* valueLabel = new QLabel(value, card);
  valueLabel->setFont(makeTelemetryValueFont(valueLabel));
  if (valueLabelOut != nullptr) {
    *valueLabelOut = valueLabel;
  }

  auto* unitLabel = new QLabel(unit, card);
  unitLabel->setFont(makeTelemetryUnitFont(unitLabel));
  unitLabel->setAlignment(Qt::AlignBottom | Qt::AlignLeft);

  valueRow->addWidget(valueLabel, 0, Qt::AlignBottom);
  valueRow->addWidget(unitLabel, 0, Qt::AlignBottom);
  valueRow->addStretch();

  layout->addWidget(titleLabel);
  layout->addLayout(valueRow);

  return card;
}

QFrame* makeFeedPlaceholder(const QString& leftTitle, const QString& rightTitle,
                            const QString& centerText, const QString& supportText,
                            int minimumHeight, QWidget* parent) {
  auto* frame = new QFrame(parent);
  frame->setFrameShape(QFrame::StyledPanel);
  frame->setFrameShadow(QFrame::Plain);
  frame->setLineWidth(1);
  frame->setMinimumHeight(minimumHeight);

  auto* layout = new QVBoxLayout(frame);
  layout->setContentsMargins(18, 16, 18, 16);
  layout->setSpacing(0);

  auto* headerRow = new QHBoxLayout;
  headerRow->setContentsMargins(0, 0, 0, 0);
  headerRow->setSpacing(theme::kCompactSpacing);

  auto* leftTitleLabel = new QLabel(leftTitle, frame);
  leftTitleLabel->setWordWrap(true);
  auto* rightTitleLabel = new QLabel(rightTitle, frame);
  rightTitleLabel->setWordWrap(true);

  QFont titleFont = makeTelemetryHeadingFont(leftTitleLabel);
  increaseFontSize(titleFont, 3.0, 3);
  leftTitleLabel->setFont(titleFont);
  rightTitleLabel->setFont(titleFont);

  headerRow->addWidget(leftTitleLabel);
  headerRow->addStretch();
  headerRow->addWidget(rightTitleLabel);

  auto* bodyLayout = new QVBoxLayout;
  bodyLayout->setContentsMargins(0, 0, 0, 0);
  bodyLayout->setSpacing(6);

  auto* centerLabel = new QLabel(centerText, frame);
  centerLabel->setWordWrap(true);
  centerLabel->setAlignment(Qt::AlignCenter);

  QFont centerFont = makeTelemetryHeadingFont(centerLabel);
  increaseFontSize(centerFont, 2.0, 2);
  centerLabel->setFont(centerFont);

  auto* supportLabel = new QLabel(supportText, frame);
  supportLabel->setWordWrap(true);
  supportLabel->setAlignment(Qt::AlignCenter);
  supportLabel->setFont(makeTelemetryUnitFont(supportLabel));

  bodyLayout->addStretch();
  bodyLayout->addWidget(centerLabel);
  bodyLayout->addWidget(supportLabel);
  bodyLayout->addStretch();

  layout->addLayout(headerRow);
  layout->addSpacing(12);
  layout->addLayout(bodyLayout, 1);

  return frame;
}

QFrame* makePanelFrame(int minimumHeight, QWidget* parent) {
  auto* frame = new QFrame(parent);
  frame->setFrameShape(QFrame::StyledPanel);
  frame->setFrameShadow(QFrame::Plain);
  frame->setLineWidth(1);
  frame->setMinimumHeight(minimumHeight);
  return frame;
}

QLabel* makeTelemetryDetailValue(const QString& objectName, QWidget* parent) {
  auto* valueLabel = new QLabel("--", parent);
  valueLabel->setObjectName(objectName);
  valueLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
  valueLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
  return valueLabel;
}

QLabel* makeWrappingTelemetryDetailValue(const QString& objectName, QWidget* parent) {
  auto* valueLabel = makeTelemetryDetailValue(objectName, parent);
  valueLabel->setWordWrap(true);
  valueLabel->setAlignment(Qt::AlignRight | Qt::AlignTop);
  valueLabel->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
  return valueLabel;
}

void addTelemetryDetailRow(QGridLayout* layout, int row, const QString& labelText,
                           QLabel** valueLabelOut, const QString& objectName, QWidget* parent) {
  auto* titleLabel = new QLabel(labelText, parent);
  auto* valueLabel = makeTelemetryDetailValue(objectName, parent);

  layout->addWidget(titleLabel, row, 0);
  layout->addWidget(valueLabel, row, 1);

  if (valueLabelOut != nullptr) {
    *valueLabelOut = valueLabel;
  }
}

void addWrappingTelemetryDetailRow(QGridLayout* layout, int row, const QString& labelText,
                                   QLabel** valueLabelOut, const QString& objectName,
                                   QWidget* parent) {
  auto* titleLabel = new QLabel(labelText, parent);
  titleLabel->setAlignment(Qt::AlignLeft | Qt::AlignTop);
  auto* valueLabel = makeWrappingTelemetryDetailValue(objectName, parent);

  layout->addWidget(titleLabel, row, 0, Qt::AlignTop);
  layout->addWidget(valueLabel, row, 1);

  if (valueLabelOut != nullptr) {
    *valueLabelOut = valueLabel;
  }
}

QString formatDecimal(double value, int decimals, const QString& suffix = QString()) {
  return QString("%1%2").arg(value, 0, 'f', decimals).arg(suffix);
}

QString formatInteger(int value) {
  return QString::number(value);
}

QString formatBoolean(bool value) {
  return value ? "True" : "False";
}

QString formatTimestamp(std::uint64_t timestampMs) {
  if (timestampMs == 0) {
    return "--";
  }

  const auto dateTime =
      QDateTime::fromMSecsSinceEpoch(static_cast<qint64>(timestampMs), QTimeZone::UTC);
  return QString("%1 UTC").arg(dateTime.toString("yyyy-MM-dd hh:mm:ss.zzz"));
}

} // namespace

TelemetryPanel::TelemetryPanel(QWidget* parent) : QWidget(parent) {
  auto* layout = new QVBoxLayout(this);
  layout->setContentsMargins(0, 0, 0, 0);
  layout->setSpacing(0);

  auto* scrollArea = new QScrollArea(this);
  scrollArea->setWidgetResizable(true);
  scrollArea->setFrameShape(QFrame::NoFrame);
  scrollArea->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

  auto* content = new QWidget(scrollArea);
  auto* contentLayout = new QVBoxLayout(content);
  contentLayout->setContentsMargins(theme::kPanelPadding, theme::kPanelPadding,
                                    theme::kPanelPadding, theme::kPanelPadding);
  contentLayout->setSpacing(theme::kPanelSpacing);

  auto* metricGrid = new QGridLayout;
  metricGrid->setContentsMargins(0, 0, 0, 0);
  metricGrid->setHorizontalSpacing(theme::kPanelContentSpacing);
  metricGrid->setVerticalSpacing(theme::kPanelContentSpacing);
  metricGrid->setColumnStretch(0, 1);
  metricGrid->setColumnStretch(1, 1);

  metricGrid->addWidget(makeMetricCard("SPEED", "--", "", &speedValueLabel_, content), 0, 0);
  metricGrid->addWidget(makeMetricCard("ALT", "--", "m", &altitudeValueLabel_, content), 0, 1);
  metricGrid->addWidget(makeMetricCard("PITCH", "--", "deg", &pitchValueLabel_, content), 1, 0);
  metricGrid->addWidget(makeMetricCard("ROLL", "--", "deg", &rollValueLabel_, content), 1, 1);

  auto* telemetryDetailsFrame = new QFrame(content);
  telemetryDetailsFrame->setFrameShape(QFrame::StyledPanel);
  telemetryDetailsFrame->setFrameShadow(QFrame::Plain);
  telemetryDetailsFrame->setLineWidth(1);

  auto* telemetryDetailsLayout = new QVBoxLayout(telemetryDetailsFrame);
  telemetryDetailsLayout->setContentsMargins(18, 16, 18, 16);
  telemetryDetailsLayout->setSpacing(theme::kPanelContentSpacing);

  auto* telemetryDetailsTitle = new QLabel("Live Telemetry", telemetryDetailsFrame);
  telemetryDetailsTitle->setFont(makeTelemetryHeadingFont(telemetryDetailsTitle));
  telemetryDetailsLayout->addWidget(telemetryDetailsTitle);

  auto* telemetryGrid = new QGridLayout;
  telemetryGrid->setContentsMargins(0, 0, 0, 0);
  telemetryGrid->setHorizontalSpacing(theme::kPanelContentSpacing);
  telemetryGrid->setVerticalSpacing(theme::kCompactSpacing);
  telemetryGrid->setColumnStretch(0, 1);
  telemetryGrid->setColumnStretch(1, 1);

  int row = 0;
  addTelemetryDetailRow(telemetryGrid, row++, "Lat", &latitudeValueLabel_, "telemetryLatitudeValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Lon", &longitudeValueLabel_,
                        "telemetryLongitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Abs Alt", &absoluteAltitudeValueLabel_,
                        "telemetryAbsoluteAltitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Rel Alt", &relativeAltitudeValueLabel_,
                        "telemetryRelativeAltitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Heading", &headingValueLabel_,
                        "telemetryHeadingValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Air Speed", &airspeedValueLabel_,
                        "telemetryAirspeedValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "X Velocity", &xVelocityValueLabel_,
                        "telemetryXVelocityValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Y Velocity", &yVelocityValueLabel_,
                        "telemetryYVelocityValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Z Velocity", &zVelocityValueLabel_,
                        "telemetryZVelocityValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Voltage", &voltageValueLabel_,
                        "telemetryVoltageValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Remaining", &remainingValueLabel_,
                        "telemetryRemainingValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "GPS Fix Type", &gpsFixTypeValueLabel_,
                        "telemetryGpsFixTypeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Satellites", &satellitesValueLabel_,
                        "telemetrySatellitesValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "HDOP", &hdopValueLabel_, "telemetryHdopValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "VDOP", &vdopValueLabel_, "telemetryVdopValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Yaw", &yawValueLabel_, "telemetryYawValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Severity", &statusSeverityValueLabel_,
                        "telemetryStatusSeverityValue", telemetryDetailsFrame);
  addWrappingTelemetryDetailRow(telemetryGrid, row++, "Message", &statusMessageValueLabel_,
                                "telemetryStatusMessageValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Is Connected", &linkConnectedValueLabel_,
                        "telemetryLinkConnectedValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "RSSI", &linkRssiValueLabel_,
                        "telemetryLinkRssiValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Latency", &linkLatencyValueLabel_,
                        "telemetryLinkLatencyValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Home Lat", &homeLatitudeValueLabel_,
                        "telemetryHomeLatitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Home Lon", &homeLongitudeValueLabel_,
                        "telemetryHomeLongitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Home Alt", &homeAltitudeValueLabel_,
                        "telemetryHomeAltitudeValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Home Valid", &homeValidValueLabel_,
                        "telemetryHomeValidValue", telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Armed", &armedValueLabel_, "telemetryArmedValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Mode", &modeValueLabel_, "telemetryModeValue",
                        telemetryDetailsFrame);
  addTelemetryDetailRow(telemetryGrid, row++, "Timestamp", &timestampValueLabel_,
                        "telemetryTimestampValue", telemetryDetailsFrame);

  telemetryDetailsLayout->addLayout(telemetryGrid);

  auto* cameraFeed = makePanelFrame(320, content);
  cameraFeed->setObjectName("telemetryCameraPlaceholder");

  auto* cameraLayout = new QVBoxLayout(cameraFeed);
  cameraLayout->setContentsMargins(18, 16, 18, 16);
  cameraLayout->setSpacing(theme::kPanelContentSpacing);

  auto* cameraHeaderRow = new QHBoxLayout;
  cameraHeaderRow->setContentsMargins(0, 0, 0, 0);
  cameraHeaderRow->setSpacing(theme::kCompactSpacing);

  cameraTitleLabel_ = new QLabel("CAMERA FEED", cameraFeed);
  cameraTitleLabel_->setWordWrap(true);
  cameraTitleLabel_->setFont(makeTelemetryHeadingFont(cameraTitleLabel_));

  cameraStatusLabel_ = new QLabel("OFFLINE", cameraFeed);
  cameraStatusLabel_->setWordWrap(true);
  cameraStatusLabel_->setFont(makeTelemetryHeadingFont(cameraStatusLabel_));

  cameraHeaderRow->addWidget(cameraTitleLabel_);
  cameraHeaderRow->addStretch();
  cameraHeaderRow->addWidget(cameraStatusLabel_, 0, Qt::AlignTop);

  cameraSourceLabel_ = new QLabel("Select an asset to preview its video feed.", cameraFeed);
  cameraSourceLabel_->setWordWrap(true);
  cameraSourceLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);

  auto* surface = new widgets::VideoFeedSurface(cameraFeed);
  surface->setObjectName("telemetryCameraFeedSurface");
  cameraFeedSurface_ = surface;

  configureVideoButton_ = new QPushButton("Add Video Feed", cameraFeed);
  configureVideoButton_->setObjectName("telemetryConfigureVideoButton");
  configureVideoButton_->setFixedHeight(theme::kPrimaryButtonHeight);
  helpers::applyNativeButtonSizing(configureVideoButton_);
  configureVideoButton_->setVisible(false);

  connect(configureVideoButton_, &QPushButton::clicked, this, [this]() {
    if (!selectedAsset_.has_value()) {
      return;
    }

    emit configureVideoStreamRequested(*selectedAsset_);
  });
  connect(surface, &widgets::VideoFeedSurface::playbackStateChanged, this,
          [this](const QString& statusText, const QString&, const QString&) {
            if (cameraStatusLabel_ != nullptr) {
              cameraStatusLabel_->setText(statusText);
            }
          });

  cameraLayout->addLayout(cameraHeaderRow);
  cameraLayout->addWidget(cameraSourceLabel_);
  cameraLayout->addWidget(surface, 1);
  cameraLayout->addWidget(configureVideoButton_, 0, Qt::AlignLeft);

  auto* pfdFeed = makeFeedPlaceholder("PRIMARY FLIGHT DISPLAY", "OFFLINE", "ATTITUDE / PFD",
                                      "Waiting for telemetry source", 460, content);
  pfdFeed->setObjectName("telemetryPfdPlaceholder");

  contentLayout->addLayout(metricGrid);
  contentLayout->addWidget(telemetryDetailsFrame);
  contentLayout->addWidget(cameraFeed);
  contentLayout->addWidget(pfdFeed);
  contentLayout->addStretch();

  scrollArea->setWidget(content);
  layout->addWidget(scrollArea);

  clearTelemetry();
  clearSelectedAsset();
}

void TelemetryPanel::clearTelemetry() {
  const auto resetLabel = [](QLabel* label, const QString& value = "--") {
    if (label != nullptr) {
      label->setText(value);
    }
  };

  resetLabel(speedValueLabel_);
  resetLabel(altitudeValueLabel_);
  resetLabel(pitchValueLabel_);
  resetLabel(rollValueLabel_);
  resetLabel(latitudeValueLabel_);
  resetLabel(longitudeValueLabel_);
  resetLabel(absoluteAltitudeValueLabel_);
  resetLabel(relativeAltitudeValueLabel_);
  resetLabel(headingValueLabel_);
  resetLabel(airspeedValueLabel_);
  resetLabel(xVelocityValueLabel_);
  resetLabel(yVelocityValueLabel_);
  resetLabel(zVelocityValueLabel_);
  resetLabel(voltageValueLabel_);
  resetLabel(remainingValueLabel_);
  resetLabel(gpsFixTypeValueLabel_);
  resetLabel(satellitesValueLabel_);
  resetLabel(hdopValueLabel_);
  resetLabel(vdopValueLabel_);
  resetLabel(yawValueLabel_);
  resetLabel(statusSeverityValueLabel_);
  resetLabel(statusMessageValueLabel_);
  resetLabel(linkConnectedValueLabel_);
  resetLabel(linkRssiValueLabel_);
  resetLabel(linkLatencyValueLabel_);
  resetLabel(homeLatitudeValueLabel_);
  resetLabel(homeLongitudeValueLabel_);
  resetLabel(homeAltitudeValueLabel_);
  resetLabel(homeValidValueLabel_);
  resetLabel(armedValueLabel_);
  resetLabel(modeValueLabel_);
  resetLabel(timestampValueLabel_);
}

void TelemetryPanel::clearSelectedAsset() {
  selectedAsset_.reset();
  refreshCameraFeedCard();
}

void TelemetryPanel::setSelectedAsset(const models::AssetLink& asset) {
  selectedAsset_ = asset;
  refreshCameraFeedCard();
}

void TelemetryPanel::setTelemetry(const application::vehicle::TelemetrySnapshot& telemetry) {
  clearTelemetry();

  if (speedValueLabel_ != nullptr && telemetry.groundSpeedMetersPerSecond.has_value()) {
    speedValueLabel_->setText(QString::number(*telemetry.groundSpeedMetersPerSecond, 'f', 2));
  }
  if (altitudeValueLabel_ != nullptr) {
    if (telemetry.relativeAltitudeMeters.has_value()) {
      altitudeValueLabel_->setText(QString::number(*telemetry.relativeAltitudeMeters, 'f', 2));
    } else if (telemetry.absoluteAltitudeMeters.has_value()) {
      altitudeValueLabel_->setText(QString::number(*telemetry.absoluteAltitudeMeters, 'f', 2));
    }
  }
  if (pitchValueLabel_ != nullptr && telemetry.pitchDeg.has_value()) {
    pitchValueLabel_->setText(QString::number(*telemetry.pitchDeg, 'f', 2));
  }
  if (rollValueLabel_ != nullptr && telemetry.rollDeg.has_value()) {
    rollValueLabel_->setText(QString::number(*telemetry.rollDeg, 'f', 2));
  }

  if (latitudeValueLabel_ != nullptr && telemetry.latitudeDeg.has_value()) {
    latitudeValueLabel_->setText(formatDecimal(*telemetry.latitudeDeg, 6));
  }
  if (longitudeValueLabel_ != nullptr && telemetry.longitudeDeg.has_value()) {
    longitudeValueLabel_->setText(formatDecimal(*telemetry.longitudeDeg, 6));
  }
  if (absoluteAltitudeValueLabel_ != nullptr && telemetry.absoluteAltitudeMeters.has_value()) {
    absoluteAltitudeValueLabel_->setText(formatDecimal(*telemetry.absoluteAltitudeMeters, 2, " m"));
  }
  if (relativeAltitudeValueLabel_ != nullptr && telemetry.relativeAltitudeMeters.has_value()) {
    relativeAltitudeValueLabel_->setText(formatDecimal(*telemetry.relativeAltitudeMeters, 2, " m"));
  }
  if (headingValueLabel_ != nullptr && telemetry.headingDeg.has_value()) {
    headingValueLabel_->setText(formatDecimal(*telemetry.headingDeg, 2, " deg"));
  }
  if (airspeedValueLabel_ != nullptr && telemetry.airspeedMetersPerSecond.has_value()) {
    airspeedValueLabel_->setText(formatDecimal(*telemetry.airspeedMetersPerSecond, 2, " m/s"));
  }
  if (xVelocityValueLabel_ != nullptr && telemetry.xVelocityMetersPerSecond.has_value()) {
    xVelocityValueLabel_->setText(formatDecimal(*telemetry.xVelocityMetersPerSecond, 2, " m/s"));
  }
  if (yVelocityValueLabel_ != nullptr && telemetry.yVelocityMetersPerSecond.has_value()) {
    yVelocityValueLabel_->setText(formatDecimal(*telemetry.yVelocityMetersPerSecond, 2, " m/s"));
  }
  if (zVelocityValueLabel_ != nullptr && telemetry.zVelocityMetersPerSecond.has_value()) {
    zVelocityValueLabel_->setText(formatDecimal(*telemetry.zVelocityMetersPerSecond, 2, " m/s"));
  }
  if (voltageValueLabel_ != nullptr && telemetry.voltageVolts.has_value()) {
    voltageValueLabel_->setText(formatDecimal(*telemetry.voltageVolts, 2, " V"));
  }
  if (remainingValueLabel_ != nullptr && telemetry.remainingPercent.has_value()) {
    remainingValueLabel_->setText(formatDecimal(*telemetry.remainingPercent, 1, " %"));
  }
  if (gpsFixTypeValueLabel_ != nullptr && telemetry.gpsFixType.has_value()) {
    gpsFixTypeValueLabel_->setText(formatInteger(*telemetry.gpsFixType));
  }
  if (satellitesValueLabel_ != nullptr && telemetry.satellites.has_value()) {
    satellitesValueLabel_->setText(formatInteger(*telemetry.satellites));
  }
  if (hdopValueLabel_ != nullptr && telemetry.hdop.has_value()) {
    hdopValueLabel_->setText(formatDecimal(*telemetry.hdop, 2));
  }
  if (vdopValueLabel_ != nullptr && telemetry.vdop.has_value()) {
    vdopValueLabel_->setText(formatDecimal(*telemetry.vdop, 2));
  }
  if (yawValueLabel_ != nullptr && telemetry.yawDeg.has_value()) {
    yawValueLabel_->setText(formatDecimal(*telemetry.yawDeg, 2));
  }
  if (statusSeverityValueLabel_ != nullptr && telemetry.statusSeverity.has_value()) {
    statusSeverityValueLabel_->setText(formatInteger(*telemetry.statusSeverity));
  }
  if (statusMessageValueLabel_ != nullptr && telemetry.statusMessage.has_value()) {
    statusMessageValueLabel_->setText(QString::fromStdString(*telemetry.statusMessage));
  }
  if (linkConnectedValueLabel_ != nullptr && telemetry.linkConnected.has_value()) {
    linkConnectedValueLabel_->setText(formatBoolean(*telemetry.linkConnected));
  }
  if (linkRssiValueLabel_ != nullptr && telemetry.linkRssi.has_value()) {
    linkRssiValueLabel_->setText(formatInteger(*telemetry.linkRssi));
  }
  if (linkLatencyValueLabel_ != nullptr && telemetry.linkLatencyMs.has_value()) {
    linkLatencyValueLabel_->setText(formatInteger(*telemetry.linkLatencyMs) + " ms");
  }
  if (homeLatitudeValueLabel_ != nullptr && telemetry.homeLatitudeDeg.has_value()) {
    homeLatitudeValueLabel_->setText(formatDecimal(*telemetry.homeLatitudeDeg, 6));
  }
  if (homeLongitudeValueLabel_ != nullptr && telemetry.homeLongitudeDeg.has_value()) {
    homeLongitudeValueLabel_->setText(formatDecimal(*telemetry.homeLongitudeDeg, 6));
  }
  if (homeAltitudeValueLabel_ != nullptr && telemetry.homeAltitudeMeters.has_value()) {
    homeAltitudeValueLabel_->setText(formatDecimal(*telemetry.homeAltitudeMeters, 2, " m"));
  }
  if (homeValidValueLabel_ != nullptr && telemetry.homeValid.has_value()) {
    homeValidValueLabel_->setText(formatBoolean(*telemetry.homeValid));
  }
  if (armedValueLabel_ != nullptr && telemetry.armed.has_value()) {
    armedValueLabel_->setText(formatBoolean(*telemetry.armed));
  }
  if (modeValueLabel_ != nullptr && telemetry.flightMode.has_value()) {
    modeValueLabel_->setText(QString::fromStdString(*telemetry.flightMode));
  }
  if (timestampValueLabel_ != nullptr && telemetry.timestampMs.has_value()) {
    timestampValueLabel_->setText(formatTimestamp(*telemetry.timestampMs));
  }
}

void TelemetryPanel::refreshCameraFeedCard() {
  auto* surface = qobject_cast<widgets::VideoFeedSurface*>(cameraFeedSurface_);
  if (surface == nullptr || cameraTitleLabel_ == nullptr || cameraStatusLabel_ == nullptr ||
      cameraSourceLabel_ == nullptr || configureVideoButton_ == nullptr) {
    return;
  }

  if (!selectedAsset_.has_value()) {
    cameraTitleLabel_->setText("CAMERA FEED");
    cameraStatusLabel_->setText("OFFLINE");
    cameraSourceLabel_->setText("Select an asset to preview its video feed.");
    configureVideoButton_->setVisible(false);
    surface->setStreamUrl(QString());
    return;
  }

  const auto& asset = *selectedAsset_;
  cameraTitleLabel_->setText(asset.callsign.trimmed().isEmpty()
                                 ? QString("CAMERA FEED")
                                 : QString("CAMERA FEED | %1").arg(asset.callsign));

  const QString streamUrl = asset.videoStreamUrl.trimmed();
  configureVideoButton_->setVisible(true);
  configureVideoButton_->setText(streamUrl.isEmpty() ? "Add Video Feed" : "Update Video Feed");

  if (streamUrl.isEmpty()) {
    cameraStatusLabel_->setText("OFFLINE");
    cameraSourceLabel_->setText(
        QString("No video feed configured for %1. Add an SRT feed to preview it here.")
            .arg(asset.callsign));
    surface->setStreamUrl(QString());
    return;
  }

  cameraSourceLabel_->setText(QString("Source: %1").arg(streamUrl));
  surface->setStreamUrl(streamUrl);
}

} // namespace e2c::ui::panels
