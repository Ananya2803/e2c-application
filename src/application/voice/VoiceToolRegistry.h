#pragma once

#include "application/vehicle/VehicleCommandApi.h"
#include "application/voice/VoiceToolTypes.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QSet>
#include <QString>

#include <functional>
#include <vector>

class QObject;

namespace e2c::application::voice {

using ToolHandler = std::function<void(const QJsonObject& arguments,
                                       vehicle::VehicleCommandApi& api, QObject* context,
                                       vehicle::CommandCallback callback)>;
using ToolSummarizer =
    std::function<QString(const QJsonObject& arguments, const QString& callsign)>;

struct ToolDefinition {
  QString name;
  QString description;
  QJsonObject parameterSchema;
  ToolCriticality criticality = ToolCriticality::SafetyCritical;
  // Action IDs from VehicleControlProfile that make this tool applicable; the tool is offered
  // when any of them is supported by a connected asset. Empty means always available.
  QSet<QString> requiredActionIds;
  ToolHandler handler;
  ToolSummarizer summarize;
};

class VoiceToolRegistry {
public:
  void registerTool(ToolDefinition definition);
  const ToolDefinition* find(const QString& name) const;
  const std::vector<ToolDefinition>& tools() const { return tools_; }

  bool isToolAvailable(const ToolDefinition& definition,
                       const QSet<QString>& availableActionIds) const;
  // Tool list in Ollama's chat-API shape, filtered to what the connected assets support.
  QJsonArray ollamaToolsJson(const QSet<QString>& availableActionIds) const;

private:
  std::vector<ToolDefinition> tools_;
};

} // namespace e2c::application::voice
