#pragma once

#include <QString>
#include <QStringList>

namespace e2c::application::voice {

// Typed wrapper over QSettings for the voice module. Reads go to the platform-native settings
// store (org/app names are set in main.cpp); every accessor returns a documented default when
// the key is unset.
class VoiceSettings {
public:
  bool enabled() const;
  void setEnabled(bool enabled);

  QString ollamaUrl() const;
  void setOllamaUrl(const QString& url);

  QString ollamaModel() const;
  void setOllamaModel(const QString& model);

  int ollamaTimeoutMs() const;
  void setOllamaTimeoutMs(int timeoutMs);

  // Whisper GGML model name, e.g. "large-v3-turbo-q5_0" or "small.en".
  QString whisperModel() const;
  void setWhisperModel(const QString& model);

  // Explicit path override; empty means resolve via resolvedWhisperModelPath().
  QString whisperModelPathOverride() const;
  void setWhisperModelPathOverride(const QString& path);

  // Resolution order: explicit override -> E2C_WHISPER_MODEL env var -> .deps/whisper-models/
  // found by walking up from the application directory -> AppDataLocation/models/.
  // Returns an empty string if no candidate file exists.
  QString resolvedWhisperModelPath() const;

  // Model names (e.g. "base.en") for every ggml-*.bin found in the search directories —
  // i.e. the models actually downloaded on this machine.
  QStringList availableWhisperModels() const;

  QString hotkey() const;
  void setHotkey(const QString& keySequence);

  QString inputDeviceId() const;
  void setInputDeviceId(const QString& deviceId);

  int confirmTimeoutSeconds() const;
  void setConfirmTimeoutSeconds(int seconds);
};

} // namespace e2c::application::voice
