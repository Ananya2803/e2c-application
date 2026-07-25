#pragma once

#include "application/voice/SpeechTranscriber.h"

#include <QString>

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

struct whisper_context;

namespace e2c::infrastructure::voice {

// SpeechTranscriber over whisper.cpp. One long-lived worker thread owns the whisper context:
// the model is expensive to load (seconds) and not re-entrant, so it is loaded lazily on the
// first job and kept resident. Results are posted back to the caller's context thread; the
// destructor stops and joins the worker before releasing the model.
class WhisperTranscriber : public application::voice::SpeechTranscriber {
public:
  explicit WhisperTranscriber(QString modelPath);
  ~WhisperTranscriber() override;

  void transcribeAsync(std::vector<float> pcm16kMono, QObject* context,
                       std::function<void(application::voice::TranscriptionResult)> callback)
      override;
  void cancel() override;
  bool isReady() const override;
  void setInitialPrompt(const QString& prompt) override;

private:
  struct Job {
    std::vector<float> pcm;
    QObject* context = nullptr;
    std::function<void(application::voice::TranscriptionResult)> callback;
    std::string initialPrompt;
  };

  void workerLoop();
  application::voice::TranscriptionResult runTranscription(const std::vector<float>& pcm,
                                                           const std::string& initialPrompt);

  QString modelPath_;
  std::string initialPrompt_; // guarded by jobMutex_
  std::thread worker_;
  std::mutex jobMutex_;
  std::condition_variable jobCv_;
  std::optional<Job> pendingJob_;
  bool stopRequested_ = false;
  std::atomic<bool> cancelRequested_{false};
  std::atomic<bool> modelLoadFailed_{false};
  whisper_context* whisperContext_ = nullptr; // touched by the worker thread only
};

} // namespace e2c::infrastructure::voice
