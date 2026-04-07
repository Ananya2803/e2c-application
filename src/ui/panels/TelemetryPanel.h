#pragma once

#include "application/vehicle/VehicleCommandApi.h"

#include <QWidget>

class QLabel;

namespace e2c::ui::panels {

class TelemetryPanel : public QWidget {
public:
  explicit TelemetryPanel(QWidget* parent = nullptr);

  void clearTelemetry();
  void setTelemetry(const application::vehicle::TelemetrySnapshot& telemetry);

private:
  QLabel* speedValueLabel_ = nullptr;
  QLabel* altitudeValueLabel_ = nullptr;
  QLabel* pitchValueLabel_ = nullptr;
  QLabel* rollValueLabel_ = nullptr;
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
};

} // namespace e2c::ui::panels
