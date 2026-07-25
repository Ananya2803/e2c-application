#include "application/voice/VoiceCommandDispatcher.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QJsonValue>

#include <utility>

namespace e2c::application::voice {

namespace {

// Voice transcripts and small LLMs mangle callsign punctuation ("Falcon 1" vs "FALCON-1"),
// so match on lowercase alphanumerics only.
QString normalizedCallsign(const QString& callsign) {
  QString normalized;
  normalized.reserve(callsign.size());
  for (const QChar character : callsign) {
    if (character.isLetterOrNumber()) {
      normalized.append(character.toLower());
    }
  }
  return normalized;
}

ToolResult errorResult(const QString& callId, const QString& message) {
  return {callId, false, message};
}

} // namespace

std::optional<QString> validateToolArguments(const QJsonObject& parameterSchema,
                                             const QJsonObject& arguments) {
  const QJsonObject properties = parameterSchema.value("properties").toObject();

  for (const auto& requiredValue : parameterSchema.value("required").toArray()) {
    const QString requiredName = requiredValue.toString();
    if (!arguments.contains(requiredName)) {
      return QString("Missing required argument '%1'.").arg(requiredName);
    }
  }

  for (auto it = arguments.constBegin(); it != arguments.constEnd(); ++it) {
    if (!properties.contains(it.key())) {
      continue; // Tolerate extra arguments a model may invent; handlers never read them.
    }
    const QJsonObject property = properties.value(it.key()).toObject();
    const QString expectedType = property.value("type").toString();
    const QJsonValue value = it.value();

    if (expectedType == "string" && !value.isString()) {
      return QString("Argument '%1' must be a string.").arg(it.key());
    }
    if (expectedType == "boolean" && !value.isBool()) {
      return QString("Argument '%1' must be a boolean.").arg(it.key());
    }
    if (expectedType == "number") {
      if (!value.isDouble()) {
        return QString("Argument '%1' must be a number.").arg(it.key());
      }
      const double number = value.toDouble();
      if (property.contains("minimum") && number < property.value("minimum").toDouble()) {
        return QString("Argument '%1' must be at least %2.")
            .arg(it.key())
            .arg(property.value("minimum").toDouble());
      }
      if (property.contains("maximum") && number > property.value("maximum").toDouble()) {
        return QString("Argument '%1' must be at most %2.")
            .arg(it.key())
            .arg(property.value("maximum").toDouble());
      }
    }
  }

  return std::nullopt;
}

VoiceCommandDispatcher::VoiceCommandDispatcher(const VoiceToolRegistry& registry,
                                               AssetDirectory& assets)
    : registry_(registry), assets_(assets) {}

std::optional<VoiceAssetInfo> VoiceCommandDispatcher::resolveAsset(const ToolCall& call) const {
  const QString requestedCallsign = call.arguments.value("callsign").toString();
  const auto assets = assets_.listAssets();

  if (requestedCallsign.isEmpty()) {
    for (const auto& asset : assets) {
      if (asset.isSelected) {
        return asset;
      }
    }
    if (assets.size() == 1) {
      return assets.front();
    }
    return std::nullopt;
  }

  const QString normalizedRequest = normalizedCallsign(requestedCallsign);
  for (const auto& asset : assets) {
    if (normalizedCallsign(asset.callsign) == normalizedRequest) {
      return asset;
    }
  }
  return std::nullopt;
}

ToolCriticality VoiceCommandDispatcher::criticalityOf(const QString& toolName) const {
  const auto* tool = registry_.find(toolName);
  // Unknown tools never execute, but classify them critical so no caller path treats them
  // as safe to run unconfirmed.
  return tool != nullptr ? tool->criticality : ToolCriticality::SafetyCritical;
}

QString VoiceCommandDispatcher::summarize(const ToolCall& call) const {
  const auto* tool = registry_.find(call.name);
  const auto asset = resolveAsset(call);
  const QString callsign = asset.has_value() ? asset->callsign : QString("unknown vehicle");
  if (tool != nullptr && tool->summarize) {
    return tool->summarize(call.arguments, callsign);
  }
  return QString("%1 — %2").arg(call.name, callsign);
}

void VoiceCommandDispatcher::dispatch(const ToolCall& call, QObject* context,
                                      ResultCallback onResult) {
  const auto* tool = registry_.find(call.name);
  if (tool == nullptr) {
    onResult(errorResult(call.id, QString("Unknown tool '%1'.").arg(call.name)));
    return;
  }

  if (auto validationError = validateToolArguments(tool->parameterSchema, call.arguments)) {
    onResult(errorResult(call.id, *validationError));
    return;
  }

  const auto asset = resolveAsset(call);
  if (!asset.has_value()) {
    const QString requested = call.arguments.value("callsign").toString();
    onResult(errorResult(call.id, requested.isEmpty()
                                      ? QString("No vehicle is selected; name a callsign.")
                                      : QString("No connected vehicle matches callsign '%1'.")
                                            .arg(requested)));
    return;
  }

  if (!registry_.isToolAvailable(*tool, asset->supportedActionIds)) {
    onResult(errorResult(call.id, QString("'%1' is not supported by %2 (%3).")
                                      .arg(call.name, asset->callsign, asset->assetTypeId)));
    return;
  }

  auto* api = assets_.apiForCallsign(asset->callsign);
  if (api == nullptr || !api->isConnected()) {
    onResult(errorResult(call.id, QString("%1 is not connected.").arg(asset->callsign)));
    return;
  }

  const QString callId = call.id;
  tool->handler(call.arguments, *api, context,
                [callId, onResult = std::move(onResult)](vehicle::CommandResult result) {
                  onResult({callId, result.accepted, QString::fromStdString(result.message)});
                });
}

} // namespace e2c::application::voice
