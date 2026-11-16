#pragma once

#include <QString>
#include <QtGlobal>

#include <functional>
#include <vector>

class QObject;

namespace e2c::application::voice {

struct TranscriptionResult {
  bool ok = false;
  QString text;
  QString error;
};

// Speech-to-text boundary implemented by infrastructure (WhisperTranscriber). Input is
// 16 kHz mono float32 PCM; the callback is delivered on the context object's thread and
// skipped if the context is destroyed first.
class SpeechTranscriber {
public:
  virtual ~SpeechTranscriber() = default;

  virtual void transcribeAsync(std::vector<float> pcm16kMono, QObject* context,
                               std::function<void(TranscriptionResult)> callback) = 0;
  virtual void cancel() = 0;
  virtual bool isReady() const = 0;

  // Domain vocabulary hint (command words, connected callsigns) used to bias recognition.
  // Greatly improves accuracy for accented speech over a fixed command set; optional.
  virtual void setInitialPrompt(const QString& prompt) {
    Q_UNUSED(prompt);
  }
};

} // namespace e2c::application::voice
