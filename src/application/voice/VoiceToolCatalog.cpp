#include "application/voice/VoiceToolCatalog.h"

#include "application/voice/VoiceToolRegistry.h"
#include "domain/navigation/GeoPoint.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QString>

#include <utility>

namespace e2c::application::voice {

namespace {

QJsonObject stringProperty(const QString& description) {
  QJsonObject property;
  property.insert("type", "string");
  property.insert("description", description);
  return property;
}

QJsonObject booleanProperty(const QString& description) {
  QJsonObject property;
  property.insert("type", "boolean");
  property.insert("description", description);
  return property;
}

QJsonObject numberProperty(const QString& description, double minimum, double maximum) {
  QJsonObject property;
  property.insert("type", "number");
  property.insert("description", description);
  property.insert("minimum", minimum);
  property.insert("maximum", maximum);
  return property;
}

QJsonObject callsignProperty() {
  return stringProperty(
      "Callsign of the target vehicle. Omit to use the currently selected vehicle.");
}

QJsonObject objectSchema(QJsonObject properties, const QStringList& required) {
  QJsonObject schema;
  schema.insert("type", "object");
  schema.insert("properties", std::move(properties));
  if (!required.isEmpty()) {
    schema.insert("required", QJsonArray::fromStringList(required));
  }
  return schema;
}

QJsonObject callsignOnlySchema() {
  QJsonObject properties;
  properties.insert("callsign", callsignProperty());
  return objectSchema(std::move(properties), {});
}

QString formatStatusSummary(const vehicle::TelemetrySnapshot& telemetry) {
  QStringList parts;
  if (telemetry.armed.has_value()) {
    parts << (*telemetry.armed ? "armed" : "disarmed");
  }
  if (telemetry.flightMode.has_value()) {
    parts << QString("mode %1").arg(QString::fromStdString(*telemetry.flightMode));
  }
  if (telemetry.relativeAltitudeMeters.has_value()) {
    parts << QString("altitude %1 m").arg(*telemetry.relativeAltitudeMeters, 0, 'f', 1);
  }
  if (telemetry.groundSpeedMetersPerSecond.has_value()) {
    parts << QString("ground speed %1 m/s").arg(*telemetry.groundSpeedMetersPerSecond, 0, 'f', 1);
  }
  if (telemetry.remainingPercent.has_value()) {
    parts << QString("battery %1%").arg(*telemetry.remainingPercent, 0, 'f', 0);
  }
  if (telemetry.latitudeDeg.has_value() && telemetry.longitudeDeg.has_value()) {
    parts << QString("position %1, %2")
                 .arg(*telemetry.latitudeDeg, 0, 'f', 6)
                 .arg(*telemetry.longitudeDeg, 0, 'f', 6);
  }
  if (parts.isEmpty()) {
    return "Telemetry is streaming but no readable fields are populated yet.";
  }
  return parts.join(", ");
}

} // namespace

void registerVehicleTools(VoiceToolRegistry& registry) {
  {
    QJsonObject properties;
    properties.insert("callsign", callsignProperty());
    properties.insert("force",
                      booleanProperty("Force arming even if pre-arm checks fail. Default false."));
    registry.registerTool(
        {"arm_vehicle",
         "Arm the vehicle's propulsion system so it is ready to move. The vehicle must be armed "
         "before takeoff or mission start.",
         objectSchema(std::move(properties), {}),
         ToolCriticality::SafetyCritical,
         {"armSystem"},
         [](const QJsonObject& args, vehicle::VehicleCommandApi& api, QObject* context,
            vehicle::CommandCallback callback) {
           api.armAsync(args.value("force").toBool(false), context, std::move(callback));
         },
         [](const QJsonObject& args, const QString& callsign) {
           QString summary = QString("ARM %1").arg(callsign);
           if (args.value("force").toBool(false)) {
             summary += " (forced)";
           }
           return summary;
         }});
  }

  {
    QJsonObject properties;
    properties.insert("callsign", callsignProperty());
    properties.insert("force",
                      booleanProperty("Force disarming even while the vehicle is in motion or "
                                      "airborne. Default false."));
    registry.registerTool(
        {"disarm_vehicle",
         "Disarm the vehicle's propulsion system. Refuses while airborne unless forced.",
         objectSchema(std::move(properties), {}),
         ToolCriticality::SafetyCritical,
         {"safe"},
         [](const QJsonObject& args, vehicle::VehicleCommandApi& api, QObject* context,
            vehicle::CommandCallback callback) {
           api.disarmAsync(args.value("force").toBool(false), context, std::move(callback));
         },
         [](const QJsonObject& args, const QString& callsign) {
           QString summary = QString("DISARM %1").arg(callsign);
           if (args.value("force").toBool(false)) {
             summary += " (forced)";
           }
           return summary;
         }});
  }

  {
    QJsonObject properties;
    properties.insert("callsign", callsignProperty());
    properties.insert(
        "altitude_meters",
        numberProperty("Target takeoff altitude above ground, in meters.", 1.0, 1000.0));
    registry.registerTool({"takeoff",
                           "Command the vehicle to take off and climb to the given altitude.",
                           objectSchema(std::move(properties), {"altitude_meters"}),
                           ToolCriticality::SafetyCritical,
                           {"takeoff"},
                           [](const QJsonObject& args, vehicle::VehicleCommandApi& api,
                              QObject* context, vehicle::CommandCallback callback) {
                             api.takeoffAsync(args.value("altitude_meters").toDouble(), context,
                                              std::move(callback));
                           },
                           [](const QJsonObject& args, const QString& callsign) {
                             return QString("TAKEOFF %1 to %2 m")
                                 .arg(callsign)
                                 .arg(args.value("altitude_meters").toDouble());
                           }});
  }

  registry.registerTool({"land",
                         "Command the vehicle to land at its current position.",
                         callsignOnlySchema(),
                         ToolCriticality::SafetyCritical,
                         {"land"},
                         [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
                            vehicle::CommandCallback callback) {
                           api.setLandModeAsync(context, std::move(callback));
                         },
                         [](const QJsonObject&, const QString& callsign) {
                           return QString("LAND %1").arg(callsign);
                         }});

  registry.registerTool(
      {"return_home",
       "Command the vehicle to return to its home/launch position (RTL for aircraft, RTB for "
       "boats).",
       callsignOnlySchema(),
       ToolCriticality::SafetyCritical,
       {"rtl", "homeRtl", "rtb"},
       [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
          vehicle::CommandCallback callback) {
         api.setReturnModeAsync(context, std::move(callback));
       },
       [](const QJsonObject&, const QString& callsign) {
         return QString("RETURN HOME %1").arg(callsign);
       }});

  registry.registerTool(
      {"hold_position",
       "Command the vehicle to hold its current position (loiter for aircraft, station-keep for "
       "boats).",
       callsignOnlySchema(),
       ToolCriticality::Benign,
       {"loiter", "holdStation"},
       [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
          vehicle::CommandCallback callback) {
         api.setHoldModeAsync(context, std::move(callback));
       },
       [](const QJsonObject&, const QString& callsign) {
         return QString("HOLD POSITION %1").arg(callsign);
       }});

  {
    QJsonObject properties;
    properties.insert("callsign", callsignProperty());
    properties.insert("latitude",
                      numberProperty("Target latitude in decimal degrees (WGS84).", -90.0, 90.0));
    properties.insert(
        "longitude", numberProperty("Target longitude in decimal degrees (WGS84).", -180.0, 180.0));
    properties.insert("altitude_meters",
                      numberProperty("Target altitude above home, in meters. Use 0 for surface "
                                     "vehicles.",
                                     0.0, 10000.0));
    registry.registerTool(
        {"goto_location",
         "Command the vehicle to fly or navigate to the given coordinates. Only use coordinates "
         "the operator explicitly stated; never invent them.",
         objectSchema(std::move(properties), {"latitude", "longitude", "altitude_meters"}),
         ToolCriticality::SafetyCritical,
         {"gotoLocation"},
         [](const QJsonObject& args, vehicle::VehicleCommandApi& api, QObject* context,
            vehicle::CommandCallback callback) {
           const domain::navigation::GeoPoint target{args.value("latitude").toDouble(),
                                                     args.value("longitude").toDouble(),
                                                     args.value("altitude_meters").toDouble()};
           api.gotoLocationAsync(target, context, std::move(callback));
         },
         [](const QJsonObject& args, const QString& callsign) {
           return QString("GOTO %1, %2 at %3 m — %4")
               .arg(args.value("latitude").toDouble(), 0, 'f', 6)
               .arg(args.value("longitude").toDouble(), 0, 'f', 6)
               .arg(args.value("altitude_meters").toDouble())
               .arg(callsign);
         }});
  }

  registry.registerTool({"start_mission",
                         "Start the mission currently uploaded to the vehicle.",
                         callsignOnlySchema(),
                         ToolCriticality::SafetyCritical,
                         {"startMission", "startPatrol"},
                         [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
                            vehicle::CommandCallback callback) {
                           api.startMissionAsync(context, std::move(callback));
                         },
                         [](const QJsonObject&, const QString& callsign) {
                           return QString("START MISSION on %1").arg(callsign);
                         }});

  registry.registerTool({"pause_mission",
                         "Pause the mission the vehicle is currently executing.",
                         callsignOnlySchema(),
                         ToolCriticality::Benign,
                         {"pauseMission"},
                         [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
                            vehicle::CommandCallback callback) {
                           api.pauseMissionAsync(context, std::move(callback));
                         },
                         [](const QJsonObject&, const QString& callsign) {
                           return QString("PAUSE MISSION on %1").arg(callsign);
                         }});

  registry.registerTool({"resume_mission",
                         "Resume the vehicle's paused mission.",
                         callsignOnlySchema(),
                         ToolCriticality::Benign,
                         {"resumeMission"},
                         [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject* context,
                            vehicle::CommandCallback callback) {
                           api.resumeMissionAsync(context, std::move(callback));
                         },
                         [](const QJsonObject&, const QString& callsign) {
                           return QString("RESUME MISSION on %1").arg(callsign);
                         }});

  registry.registerTool(
      {"get_vehicle_status",
       "Report the vehicle's current status (armed state, mode, altitude, speed, battery, "
       "position). Read-only; never sends anything to the vehicle.",
       callsignOnlySchema(),
       ToolCriticality::Benign,
       {},
       [](const QJsonObject&, vehicle::VehicleCommandApi& api, QObject*,
          vehicle::CommandCallback callback) {
         const auto telemetry = api.latestTelemetry();
         if (!telemetry.has_value()) {
           callback({true, "No telemetry received from this vehicle yet."});
           return;
         }
         callback({true, formatStatusSummary(*telemetry).toStdString()});
       },
       [](const QJsonObject&, const QString& callsign) {
         return QString("Report status of %1").arg(callsign);
       }});
}

} // namespace e2c::application::voice
