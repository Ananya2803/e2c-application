#include "application/voice/VoiceToolRegistry.h"

namespace e2c::application::voice {

void VoiceToolRegistry::registerTool(ToolDefinition definition) {
  tools_.push_back(std::move(definition));
}

const ToolDefinition* VoiceToolRegistry::find(const QString& name) const {
  for (const auto& tool : tools_) {
    if (tool.name == name) {
      return &tool;
    }
  }
  return nullptr;
}

bool VoiceToolRegistry::isToolAvailable(const ToolDefinition& definition,
                                        const QSet<QString>& availableActionIds) const {
  if (definition.requiredActionIds.isEmpty()) {
    return true;
  }
  return definition.requiredActionIds.intersects(availableActionIds);
}

QJsonArray VoiceToolRegistry::ollamaToolsJson(const QSet<QString>& availableActionIds) const {
  QJsonArray tools;
  for (const auto& tool : tools_) {
    if (!isToolAvailable(tool, availableActionIds)) {
      continue;
    }
    QJsonObject function;
    function.insert("name", tool.name);
    function.insert("description", tool.description);
    function.insert("parameters", tool.parameterSchema);
    QJsonObject entry;
    entry.insert("type", "function");
    entry.insert("function", function);
    tools.append(entry);
  }
  return tools;
}

} // namespace e2c::application::voice
