#pragma once

#include "application/voice/AssetDirectory.h"
#include "application/voice/VoiceToolRegistry.h"
#include "application/voice/VoiceToolTypes.h"

#include <QString>

#include <functional>
#include <optional>

class QObject;

namespace e2c::application::voice {

// Validates and executes a single LLM tool call against the vehicle command API. Deliberately
// confirmation-agnostic: the safety gate lives in the controller, so this class stays a pure
// argument-checking/dispatch step.
class VoiceCommandDispatcher {
public:
  using ResultCallback = std::function<void(ToolResult)>;

  VoiceCommandDispatcher(const VoiceToolRegistry& registry, AssetDirectory& assets);

  // Resolves the target asset and API live at call time (the asset may have been removed while
  // a confirmation card was pending), validates arguments against the tool schema, and invokes
  // the handler. The callback fires exactly once, on the context's thread for vehicle commands.
  void dispatch(const ToolCall& call, QObject* context, ResultCallback onResult);

  ToolCriticality criticalityOf(const QString& toolName) const;
  // Human-readable action summary for confirmation cards, e.g. "TAKEOFF Falcon-1 to 25 m".
  QString summarize(const ToolCall& call) const;
  // Callsign the call would target: explicit argument, else the currently selected asset.
  std::optional<VoiceAssetInfo> resolveAsset(const ToolCall& call) const;

private:
  const VoiceToolRegistry& registry_;
  AssetDirectory& assets_;
};

// Exposed for tests: validates `arguments` against a JSON-schema subset (required fields,
// string/number/boolean types, numeric minimum/maximum). Returns an error message or nullopt.
std::optional<QString> validateToolArguments(const QJsonObject& parameterSchema,
                                             const QJsonObject& arguments);

} // namespace e2c::application::voice
