#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "ui/models/AssetLink.h"

#include <optional>
#include <QWidget>

class QLabel;
class QPushButton;

namespace e2c::ui::widgets {
class AttitudeIndicator;
} // namespace e2c::ui::widgets

namespace e2c::ui::panels {

class TelemetryPanel : public QWidget {
  Q_OBJECT

public:
  explicit TelemetryPanel(QWidget* parent = nullptr);

  void clearTelemetry();
  void clearSelectedAsset();
  void setSelectedAsset(const models::AssetLink& asset);
  void setTelemetry(const application::vehicle::TelemetrySnapshot& telemetry);

signals:
  void configureVideoStreamRequested(const models::AssetLink& asset);

private:
  void clearTelemetryLabels();
  void refreshCameraFeedCard();
  void refreshAttitudeIndicator(const application::vehicle::TelemetrySnapshot& telemetry);

  QLabel* speedValueLabel_ = nullptr;
  QLabel* altitudeValueLabel_ = nullptr;
  QLabel* headingMetricLabel_ = nullptr;
  QLabel* batteryMetricLabel_ = nullptr;
  QLabel* latitudeValueLabel_ = nullptr;
  QLabel* longitudeValueLabel_ = nullptr;
  QLabel* absoluteAltitudeValueLabel_ = nullptr;
  QLabel* relativeAltitudeValueLabel_ = nullptr;
  QLabel* headingValueLabel_ = nullptr;
  QLabel* airspeedValueLabel_ = nullptr;
  QLabel* xVelocityValueLabel_ = nullptr;
  QLabel* yVelocityValueLabel_ = nullptr;
  QLabel* zVelocityValueLabel_ = nullptr;
  QLabel* voltageValueLabel_ = nullptr;
  QLabel* remainingValueLabel_ = nullptr;
  QLabel* gpsFixTypeValueLabel_ = nullptr;
  QLabel* satellitesValueLabel_ = nullptr;
  QLabel* hdopValueLabel_ = nullptr;
  QLabel* vdopValueLabel_ = nullptr;
  QLabel* yawValueLabel_ = nullptr;
  QLabel* statusSeverityValueLabel_ = nullptr;
  QLabel* statusMessageValueLabel_ = nullptr;
  QLabel* linkConnectedValueLabel_ = nullptr;
  QLabel* linkRssiValueLabel_ = nullptr;
  QLabel* linkLatencyValueLabel_ = nullptr;
  QLabel* homeLatitudeValueLabel_ = nullptr;
  QLabel* homeLongitudeValueLabel_ = nullptr;
  QLabel* homeAltitudeValueLabel_ = nullptr;
  QLabel* homeValidValueLabel_ = nullptr;
  QLabel* armedValueLabel_ = nullptr;
  QLabel* modeValueLabel_ = nullptr;
  QLabel* timestampValueLabel_ = nullptr;
  QLabel* pfdStatusLabel_ = nullptr;
  widgets::AttitudeIndicator* attitudeIndicator_ = nullptr;
  QLabel* cameraTitleLabel_ = nullptr;
  QLabel* cameraStatusLabel_ = nullptr;
  QLabel* cameraSourceLabel_ = nullptr;
  QWidget* cameraFeedSurface_ = nullptr;
  QPushButton* configureVideoButton_ = nullptr;
  std::optional<models::AssetLink> selectedAsset_;
};

} // namespace e2c::ui::panels
