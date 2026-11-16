#pragma once

namespace e2c::application::voice {

class VoiceToolRegistry;

// Registers every vehicle-command tool exposed to the voice LLM. Single home of the tool
// schemas, criticality classification, and confirmation summaries.
void registerVehicleTools(VoiceToolRegistry& registry);

} // namespace e2c::application::voice
