#pragma once

#include <QAudioFormat>
#include <QObject>
#include <QString>

#include <vector>

class QAudioSource;
class QIODevice;

namespace e2c::infrastructure::voice {

// Push-to-talk microphone capture. Prefers 16 kHz mono float (whisper's input format); when
// the device refuses that, captures at the device's native rate/channels and downmixes plus
// band-limited resamples in stop(), which also conditions the clip (AudioConditioning.h).
// Capture is capped at ~30 s.
class MicrophoneCapture : public QObject {
  Q_OBJECT

public:
  explicit MicrophoneCapture(QObject* parent = nullptr);

  bool isCapturing() const {
    return ioDevice_ != nullptr;
  }
  void start(const QString& preferredDeviceId = {});
  // Ends capture and returns the recording as 16 kHz mono float PCM (empty on failure).
  std::vector<float> stop();

  // Raw (pre-gate, pre-normalization) 16 kHz mono PCM of the most recent capture — kept even
  // when stop() gated the clip as silence, so operators can audit what the mic actually heard.
  const std::vector<float>& lastCapture() const {
    return lastCapture_;
  }
  // Writes 16 kHz mono float PCM as a standard 16-bit PCM WAV file for debug playback.
  static bool writeWavFile(const QString& path, const std::vector<float>& pcm16kMono);

signals:
  // Peak level of the latest chunk in [0, 1]; drives the mic button's recording feedback.
  void levelChanged(float level);
  void captureFailed(const QString& reason);

private:
  void readAvailableAudio();
  void appendSamples(const QByteArray& bytes);

  QAudioSource* source_ = nullptr;
  QIODevice* ioDevice_ = nullptr;
  QAudioFormat captureFormat_;
  std::vector<float> monoSamples_; // at captureFormat_.sampleRate()
  std::vector<float> lastCapture_; // at kTargetSampleRate
};

} // namespace e2c::infrastructure::voice
