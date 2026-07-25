#include "application/voice/VoiceSettings.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QSettings>
#include <QStandardPaths>
#include <QStringList>

namespace e2c::application::voice {

namespace {

constexpr auto kEnabledKey = "voice/enabled";
constexpr auto kOllamaUrlKey = "voice/ollamaUrl";
constexpr auto kOllamaModelKey = "voice/ollamaModel";
constexpr auto kOllamaTimeoutMsKey = "voice/ollamaTimeoutMs";
constexpr auto kWhisperModelKey = "voice/whisperModel";
constexpr auto kWhisperModelPathKey = "voice/whisperModelPath";
constexpr auto kHotkeyKey = "voice/hotkey";
constexpr auto kInputDeviceIdKey = "voice/inputDeviceId";
constexpr auto kConfirmTimeoutSecondsKey = "voice/confirmTimeoutS";

constexpr auto kDefaultOllamaUrl = "http://127.0.0.1:11434";
constexpr auto kDefaultOllamaModel = "qwen2.5:7b-instruct";
constexpr int kDefaultOllamaTimeoutMs = 30000;
constexpr auto kDefaultWhisperModel = "large-v3-turbo-q5_0";

// Directories searched for ggml-*.bin models, in priority order: the repo-local
// .deps/whisper-models (dev builds run out of build/<type>/ inside the repo, so walk up
// towards the repo root) and the per-user application data location.
QStringList whisperModelSearchDirs() {
  QStringList dirs;
  QDir searchDir(QCoreApplication::applicationDirPath());
  for (int depth = 0; depth < 6; ++depth) {
    const QString candidate = searchDir.filePath(".deps/whisper-models");
    if (QFileInfo::exists(candidate)) {
      dirs.append(candidate);
    }
    if (!searchDir.cdUp()) {
      break;
    }
  }
  const QString appDataDir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
  dirs.append(QDir(appDataDir).filePath("models"));
  return dirs;
}
constexpr auto kDefaultHotkey = "F9";
constexpr int kDefaultConfirmTimeoutSeconds = 30;

} // namespace

bool VoiceSettings::enabled() const {
  return QSettings().value(kEnabledKey, true).toBool();
}

void VoiceSettings::setEnabled(bool enabled) {
  QSettings().setValue(kEnabledKey, enabled);
}

QString VoiceSettings::ollamaUrl() const {
  return QSettings().value(kOllamaUrlKey, kDefaultOllamaUrl).toString();
}

void VoiceSettings::setOllamaUrl(const QString& url) {
  QSettings().setValue(kOllamaUrlKey, url);
}

QString VoiceSettings::ollamaModel() const {
  return QSettings().value(kOllamaModelKey, kDefaultOllamaModel).toString();
}

void VoiceSettings::setOllamaModel(const QString& model) {
  QSettings().setValue(kOllamaModelKey, model);
}

int VoiceSettings::ollamaTimeoutMs() const {
  return QSettings().value(kOllamaTimeoutMsKey, kDefaultOllamaTimeoutMs).toInt();
}

void VoiceSettings::setOllamaTimeoutMs(int timeoutMs) {
  QSettings().setValue(kOllamaTimeoutMsKey, timeoutMs);
}

QString VoiceSettings::whisperModel() const {
  return QSettings().value(kWhisperModelKey, kDefaultWhisperModel).toString();
}

void VoiceSettings::setWhisperModel(const QString& model) {
  QSettings().setValue(kWhisperModelKey, model);
}

QString VoiceSettings::whisperModelPathOverride() const {
  return QSettings().value(kWhisperModelPathKey).toString();
}

void VoiceSettings::setWhisperModelPathOverride(const QString& path) {
  QSettings().setValue(kWhisperModelPathKey, path);
}

QString VoiceSettings::resolvedWhisperModelPath() const {
  const QString override = whisperModelPathOverride();
  if (!override.isEmpty() && QFileInfo::exists(override)) {
    return override;
  }

  const QString envPath = qEnvironmentVariable("E2C_WHISPER_MODEL");
  if (!envPath.isEmpty() && QFileInfo::exists(envPath)) {
    return envPath;
  }

  const QString modelFileName = QString("ggml-%1.bin").arg(whisperModel());
  for (const QString& dirPath : whisperModelSearchDirs()) {
    const QString candidate = QDir(dirPath).filePath(modelFileName);
    if (QFileInfo::exists(candidate)) {
      return candidate;
    }
  }
  return {};
}

QStringList VoiceSettings::availableWhisperModels() const {
  QStringList models;
  for (const QString& dirPath : whisperModelSearchDirs()) {
    const QDir dir(dirPath);
    for (const QString& fileName : dir.entryList({"ggml-*.bin"}, QDir::Files, QDir::Name)) {
      QString name = fileName;
      name.remove(0, QStringLiteral("ggml-").size());
      name.chop(QStringLiteral(".bin").size());
      if (!name.isEmpty() && !models.contains(name)) {
        models.append(name);
      }
    }
  }
  return models;
}

QString VoiceSettings::hotkey() const {
  return QSettings().value(kHotkeyKey, kDefaultHotkey).toString();
}

void VoiceSettings::setHotkey(const QString& keySequence) {
  QSettings().setValue(kHotkeyKey, keySequence);
}

QString VoiceSettings::inputDeviceId() const {
  return QSettings().value(kInputDeviceIdKey).toString();
}

void VoiceSettings::setInputDeviceId(const QString& deviceId) {
  QSettings().setValue(kInputDeviceIdKey, deviceId);
}

int VoiceSettings::confirmTimeoutSeconds() const {
  return QSettings().value(kConfirmTimeoutSecondsKey, kDefaultConfirmTimeoutSeconds).toInt();
}

void VoiceSettings::setConfirmTimeoutSeconds(int seconds) {
  QSettings().setValue(kConfirmTimeoutSecondsKey, seconds);
}

} // namespace e2c::application::voice
