#include "infrastructure/voice/WhisperTranscriber.h"

#include "infrastructure/voice/TranscriptFilters.h"

#include <QFileInfo>
#include <QMetaObject>
#include <QObject>

#include <whisper.h>

#include <algorithm>
#include <cmath>
#include <utility>

namespace e2c::infrastructure::voice {

using application::voice::TranscriptionResult;

namespace {

bool shouldAbort(void* userData) {
  return static_cast<std::atomic<bool>*>(userData)->load();
}

} // namespace

WhisperTranscriber::WhisperTranscriber(QString modelPath) : modelPath_(std::move(modelPath)) {
  worker_ = std::thread([this]() { workerLoop(); });
}

WhisperTranscriber::~WhisperTranscriber() {
  {
    std::lock_guard<std::mutex> lock(jobMutex_);
    stopRequested_ = true;
    pendingJob_.reset();
  }
  cancelRequested_.store(true);
  jobCv_.notify_all();
  if (worker_.joinable()) {
    worker_.join();
  }
  if (whisperContext_ != nullptr) {
    whisper_free(whisperContext_);
  }
}

bool WhisperTranscriber::isReady() const {
  return !modelLoadFailed_.load() && !modelPath_.isEmpty() && QFileInfo::exists(modelPath_);
}

void WhisperTranscriber::cancel() {
  cancelRequested_.store(true);
  std::lock_guard<std::mutex> lock(jobMutex_);
  pendingJob_.reset();
}

void WhisperTranscriber::setInitialPrompt(const QString& prompt) {
  std::lock_guard<std::mutex> lock(jobMutex_);
  initialPrompt_ = prompt.toStdString();
}

void WhisperTranscriber::transcribeAsync(std::vector<float> pcm16kMono, QObject* context,
                                         std::function<void(TranscriptionResult)> callback) {
  cancelRequested_.store(false);
  {
    std::lock_guard<std::mutex> lock(jobMutex_);
    pendingJob_ = Job{std::move(pcm16kMono), context, std::move(callback), initialPrompt_};
  }
  jobCv_.notify_one();
}

void WhisperTranscriber::workerLoop() {
  while (true) {
    Job job;
    {
      std::unique_lock<std::mutex> lock(jobMutex_);
      jobCv_.wait(lock, [this]() { return stopRequested_ || pendingJob_.has_value(); });
      if (stopRequested_) {
        return;
      }
      job = std::move(*pendingJob_);
      pendingJob_.reset();
    }

    TranscriptionResult result = runTranscription(job.pcm, job.initialPrompt);

    if (job.context != nullptr) {
      // Queued delivery tied to the context's lifetime, matching the command API's pattern:
      // if the context dies before the event runs, Qt drops the invocation.
      QMetaObject::invokeMethod(
          job.context,
          [callback = std::move(job.callback), result = std::move(result)]() mutable {
            callback(std::move(result));
          },
          Qt::QueuedConnection);
    } else {
      job.callback(std::move(result));
    }
  }
}

TranscriptionResult WhisperTranscriber::runTranscription(const std::vector<float>& pcm,
                                                         const std::string& initialPrompt) {
  if (whisperContext_ == nullptr) {
    if (modelPath_.isEmpty() || !QFileInfo::exists(modelPath_)) {
      modelLoadFailed_.store(true);
      return {false,
              {},
              QString("Whisper model not found%1. Run ./scripts/setup-whisper.sh "
                      "--model large-v3-turbo-q5_0.")
                  .arg(modelPath_.isEmpty() ? QString() : QString(" at %1").arg(modelPath_))};
    }
    whisper_context_params contextParams = whisper_context_default_params();
    whisperContext_ =
        whisper_init_from_file_with_params(modelPath_.toStdString().c_str(), contextParams);
    if (whisperContext_ == nullptr) {
      modelLoadFailed_.store(true);
      return {false, {}, QString("Failed to load whisper model from %1.").arg(modelPath_)};
    }
  }

  // Whisper invents filler text ("you", "Thank you.") when run on silence, and its own
  // no-speech probabilities are unreliable for such clips — gate on signal energy instead.
  double sumSquares = 0.0;
  for (const float sample : pcm) {
    sumSquares += static_cast<double>(sample) * sample;
  }
  const double rms = pcm.empty() ? 0.0 : std::sqrt(sumSquares / static_cast<double>(pcm.size()));
  if (rms < 0.0015) {
    return {true, {}, {}};
  }

  // Padding the clip with silence keeps whisper above its ~1 s minimum, protects words
  // clipped right at the push-to-talk edges, and gives the decoder settling room.
  constexpr std::size_t kPadSamples = 16000 * 3 / 10; // 300 ms at 16 kHz
  std::vector<float> paddedPcm;
  paddedPcm.reserve(pcm.size() + 2 * kPadSamples);
  paddedPcm.assign(kPadSamples, 0.0F);
  paddedPcm.insert(paddedPcm.end(), pcm.begin(), pcm.end());
  paddedPcm.insert(paddedPcm.end(), kPadSamples, 0.0F);
  if (paddedPcm.size() < 16000 * 11 / 10) {
    paddedPcm.resize(16000 * 11 / 10, 0.0F);
  }

  // Beam search over a short command clip costs little extra (the decoder is tiny next to the
  // encoder, especially for the turbo models) and is markedly more robust than greedy decoding
  // on rare words such as callsigns and on accented speech.
  whisper_full_params params = whisper_full_default_params(WHISPER_SAMPLING_BEAM_SEARCH);
  params.beam_search.beam_size = 5;
  params.language = "en";
  params.translate = false;
  params.no_timestamps = true;
  params.print_progress = false;
  params.print_realtime = false;
  params.print_special = false;
  params.print_timestamps = false;
  // Short quiet clips make whisper hallucinate filler ("you", "[BLANK_AUDIO]", "(speaking
  // in foreign language)"); suppress non-speech tokens and drop no-speech segments below.
  params.suppress_blank = true;
  params.suppress_nst = true;
  if (!initialPrompt.empty()) {
    params.initial_prompt = initialPrompt.c_str();
  }
  params.n_threads = static_cast<int>(std::clamp(std::thread::hardware_concurrency() / 2U, 2U, 8U));
  params.abort_callback = shouldAbort;
  params.abort_callback_user_data = &cancelRequested_;

  const int status =
      whisper_full(whisperContext_, params, paddedPcm.data(), static_cast<int>(paddedPcm.size()));
  if (cancelRequested_.load()) {
    return {false, {}, "Transcription cancelled."};
  }
  if (status != 0) {
    return {false, {}, QString("Whisper inference failed (status %1).").arg(status)};
  }

  QString text;
  const int segmentCount = whisper_full_n_segments(whisperContext_);
  for (int i = 0; i < segmentCount; ++i) {
    if (whisper_full_get_segment_no_speech_prob(whisperContext_, i) > 0.5F) {
      continue;
    }
    const QString segment =
        QString::fromUtf8(whisper_full_get_segment_text(whisperContext_, i)).trimmed();
    // Whisper reports non-speech events as bracketed/parenthesised annotations.
    if (segment.isEmpty() || (segment.startsWith('[') && segment.endsWith(']')) ||
        (segment.startsWith('(') && segment.endsWith(')'))) {
      continue;
    }
    if (!text.isEmpty()) {
      text += ' ';
    }
    text += segment;
  }
  return {true, cleanWhisperTranscript(text, QString::fromStdString(initialPrompt)), {}};
}

} // namespace e2c::infrastructure::voice
