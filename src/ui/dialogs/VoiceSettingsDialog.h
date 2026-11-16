#pragma once

#include <QDialog>
#include <QStringList>

#include <functional>

class QComboBox;
class QKeySequenceEdit;
class QLabel;
class QLineEdit;
class QSpinBox;

namespace e2c::application::voice {
class VoiceSettings;
}

namespace e2c::ui::dialogs {

// Edits the voice module configuration (Ollama endpoint/model, push-to-talk hotkey, audio
// input device, whisper model). Writes through to VoiceSettings on accept.
class VoiceSettingsDialog : public QDialog {
  Q_OBJECT

public:
  // Queries the models available on an Ollama URL; the composition root backs this with
  // OllamaChatClient::listModels so the dialog stays free of infrastructure types.
  using ModelListFetcher =
      std::function<void(const QString& baseUrl, QObject* context,
                         std::function<void(bool ok, QStringList models, QString error)> callback)>;

  explicit VoiceSettingsDialog(application::voice::VoiceSettings& settings,
                               ModelListFetcher fetchModels, QWidget* parent = nullptr);

private:
  void refreshModelList();
  void applyAndAccept();

  application::voice::VoiceSettings& settings_;
  ModelListFetcher fetchModels_;
  QLineEdit* ollamaUrlEdit_ = nullptr;
  QComboBox* ollamaModelCombo_ = nullptr;
  QLabel* modelListStatusLabel_ = nullptr;
  QSpinBox* ollamaTimeoutSpin_ = nullptr;
  QKeySequenceEdit* hotkeyEdit_ = nullptr;
  QComboBox* inputDeviceCombo_ = nullptr;
  QComboBox* whisperModelCombo_ = nullptr;
};

} // namespace e2c::ui::dialogs
