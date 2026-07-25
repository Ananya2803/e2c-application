#include "ui/dialogs/VoiceSettingsDialog.h"

#include "application/voice/VoiceSettings.h"
#include "ui/theme/UiTokens.h"

#include <QAudioDevice>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QKeySequenceEdit>
#include <QLabel>
#include <QLineEdit>
#include <QMediaDevices>
#include <QSpinBox>

#include <utility>

namespace e2c::ui::dialogs {

VoiceSettingsDialog::VoiceSettingsDialog(application::voice::VoiceSettings& settings,
                                         ModelListFetcher fetchModels, QWidget* parent)
    : QDialog(parent), settings_(settings), fetchModels_(std::move(fetchModels)) {
  setWindowTitle("Voice Assistant Settings");
  setModal(true);

  auto* layout = new QFormLayout(this);
  layout->setContentsMargins(theme::kPanelContentPadding, theme::kPanelContentPadding,
                             theme::kPanelContentPadding, theme::kPanelContentPadding);
  layout->setSpacing(theme::kPanelContentSpacing);

  ollamaUrlEdit_ = new QLineEdit(settings_.ollamaUrl(), this);
  layout->addRow("Ollama URL", ollamaUrlEdit_);

  // Editable so a model can still be typed when the server is unreachable or not saved yet.
  ollamaModelCombo_ = new QComboBox(this);
  ollamaModelCombo_->setObjectName("ollamaModelCombo");
  ollamaModelCombo_->setEditable(true);
  ollamaModelCombo_->setCurrentText(settings_.ollamaModel());
  layout->addRow("Ollama model", ollamaModelCombo_);

  modelListStatusLabel_ = new QLabel(this);
  modelListStatusLabel_->setObjectName("ollamaModelListStatus");
  modelListStatusLabel_->setWordWrap(true);
  layout->addRow(QString(), modelListStatusLabel_);

  ollamaTimeoutSpin_ = new QSpinBox(this);
  ollamaTimeoutSpin_->setRange(1000, 300000);
  ollamaTimeoutSpin_->setSingleStep(1000);
  ollamaTimeoutSpin_->setSuffix(" ms");
  ollamaTimeoutSpin_->setValue(settings_.ollamaTimeoutMs());
  layout->addRow("Ollama timeout", ollamaTimeoutSpin_);

  hotkeyEdit_ = new QKeySequenceEdit(QKeySequence(settings_.hotkey()), this);
  layout->addRow("Push-to-talk key", hotkeyEdit_);

  inputDeviceCombo_ = new QComboBox(this);
  inputDeviceCombo_->addItem("System default", QString());
  const QString configuredDeviceId = settings_.inputDeviceId();
  for (const auto& device : QMediaDevices::audioInputs()) {
    const QString deviceId = QString::fromUtf8(device.id());
    inputDeviceCombo_->addItem(device.description(), deviceId);
    if (deviceId == configuredDeviceId) {
      inputDeviceCombo_->setCurrentIndex(inputDeviceCombo_->count() - 1);
    }
  }
  layout->addRow("Microphone", inputDeviceCombo_);

  // Only models actually downloaded on this machine are offered; the configured one is kept
  // in the list even if its file has gone missing so reopening the dialog never loses it.
  whisperModelCombo_ = new QComboBox(this);
  whisperModelCombo_->setObjectName("whisperModelCombo");
  whisperModelCombo_->addItems(settings_.availableWhisperModels());
  if (whisperModelCombo_->findText(settings_.whisperModel()) < 0) {
    whisperModelCombo_->insertItem(0, settings_.whisperModel());
  }
  whisperModelCombo_->setCurrentText(settings_.whisperModel());
  whisperModelCombo_->setToolTip(
      "Speech models found on this machine. Download more with "
      "./scripts/setup-whisper.sh --model <name> (e.g. large-v3-turbo-q5_0, base.en).");
  layout->addRow("Whisper model", whisperModelCombo_);

  auto* buttons =
      new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
  connect(buttons, &QDialogButtonBox::accepted, this, &VoiceSettingsDialog::applyAndAccept);
  connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
  layout->addRow(buttons);

  connect(ollamaUrlEdit_, &QLineEdit::editingFinished, this,
          &VoiceSettingsDialog::refreshModelList);
  refreshModelList();
}

void VoiceSettingsDialog::refreshModelList() {
  if (!fetchModels_) {
    return;
  }
  modelListStatusLabel_->setText("Loading models…");
  fetchModels_(ollamaUrlEdit_->text(), this,
               [this](bool ok, QStringList models, QString error) {
                 if (!ok) {
                   modelListStatusLabel_->setText(
                       QString("Couldn't list models: %1").arg(error));
                   return;
                 }
                 const QString selected = ollamaModelCombo_->currentText();
                 ollamaModelCombo_->clear();
                 ollamaModelCombo_->addItems(models);
                 ollamaModelCombo_->setCurrentText(selected);
                 modelListStatusLabel_->setText(
                     models.isEmpty() ? QString("No models installed on this server; "
                                                "run `ollama pull <model>` there.")
                                      : QString("%1 model(s) available.").arg(models.size()));
               });
}

void VoiceSettingsDialog::applyAndAccept() {
  settings_.setOllamaUrl(ollamaUrlEdit_->text().trimmed());
  settings_.setOllamaModel(ollamaModelCombo_->currentText().trimmed());
  settings_.setOllamaTimeoutMs(ollamaTimeoutSpin_->value());
  if (!hotkeyEdit_->keySequence().isEmpty()) {
    settings_.setHotkey(hotkeyEdit_->keySequence().toString());
  }
  settings_.setInputDeviceId(inputDeviceCombo_->currentData().toString());
  settings_.setWhisperModel(whisperModelCombo_->currentText().trimmed());
  accept();
}

} // namespace e2c::ui::dialogs
