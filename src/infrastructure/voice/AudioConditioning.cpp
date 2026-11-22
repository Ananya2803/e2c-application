#include "infrastructure/voice/AudioConditioning.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace e2c::infrastructure::voice {

namespace {

constexpr double kPi = 3.14159265358979323846;

// Blackman-windowed sinc low-pass with unity DC gain. cutoff is in cycles per input sample.
std::vector<double> lowPassKernel(double cutoff, int halfTaps) {
  std::vector<double> kernel(static_cast<std::size_t>(2 * halfTaps + 1));
  double sum = 0.0;
  for (int n = -halfTaps; n <= halfTaps; ++n) {
    const double x = 2.0 * cutoff * n;
    const double sinc = n == 0 ? 1.0 : std::sin(kPi * x) / (kPi * x);
    const double phase = kPi * n / halfTaps;
    const double window = 0.42 + 0.5 * std::cos(phase) + 0.08 * std::cos(2.0 * phase);
    const double tap = sinc * window;
    kernel[static_cast<std::size_t>(n + halfTaps)] = tap;
    sum += tap;
  }
  for (double& tap : kernel) {
    tap /= sum;
  }
  return kernel;
}

} // namespace

std::vector<float> resampleTo16kHz(const std::vector<float>& input, int inputRate) {
  if (input.empty() || inputRate <= 0 || inputRate == kWhisperSampleRate) {
    return input;
  }
  const double ratio = static_cast<double>(inputRate) / kWhisperSampleRate;

  // Downsampling: band-limit to ~7 kHz (output Nyquist minus the filter's transition band).
  // The filter length scales with the ratio so the transition width stays ~2.7 kHz at any
  // input rate. Upsampling (e.g. an 8 kHz headset) needs no anti-aliasing.
  std::vector<double> kernel;
  int halfTaps = 0;
  if (ratio > 1.0) {
    halfTaps = static_cast<int>(std::ceil(16.0 * ratio));
    kernel = lowPassKernel(0.44 / ratio, halfTaps);
  }

  const auto inputSize = static_cast<std::ptrdiff_t>(input.size());
  // Only the filtered samples the interpolator touches are computed (two per output sample),
  // which is far cheaper than filtering the whole input at the device rate.
  const auto filteredAt = [&](std::ptrdiff_t index) -> double {
    if (kernel.empty()) {
      return input[static_cast<std::size_t>(index)];
    }
    double acc = 0.0;
    const std::ptrdiff_t first = std::max<std::ptrdiff_t>(0, index - halfTaps);
    const std::ptrdiff_t last = std::min<std::ptrdiff_t>(inputSize - 1, index + halfTaps);
    for (std::ptrdiff_t j = first; j <= last; ++j) {
      acc += kernel[static_cast<std::size_t>(j - index + halfTaps)] *
             input[static_cast<std::size_t>(j)];
    }
    return acc;
  };

  const auto outputSize = static_cast<std::size_t>(static_cast<double>(input.size()) / ratio);
  std::vector<float> output;
  output.reserve(outputSize);
  for (std::size_t i = 0; i < outputSize; ++i) {
    const double position = static_cast<double>(i) * ratio;
    const auto index = static_cast<std::ptrdiff_t>(position);
    const double fraction = position - static_cast<double>(index);
    const double current = filteredAt(index);
    const double next = index + 1 < inputSize ? filteredAt(index + 1) : current;
    output.push_back(static_cast<float>(current + fraction * (next - current)));
  }
  return output;
}

void applyHighPass(std::vector<float>& samples, int sampleRate, double cutoffHz) {
  if (samples.empty() || sampleRate <= 0 || cutoffHz <= 0.0 || cutoffHz >= sampleRate / 2.0) {
    return;
  }
  // RBJ audio-EQ-cookbook high-pass biquad, Q = 1/sqrt(2) (Butterworth).
  const double w0 = 2.0 * kPi * cutoffHz / sampleRate;
  const double cosW0 = std::cos(w0);
  const double alpha = std::sin(w0) / std::sqrt(2.0);
  const double a0 = 1.0 + alpha;
  const double b0 = (1.0 + cosW0) / 2.0 / a0;
  const double b1 = -(1.0 + cosW0) / a0;
  const double b2 = b0;
  const double a1 = -2.0 * cosW0 / a0;
  const double a2 = (1.0 - alpha) / a0;

  // Seed the history with the first sample so a DC offset doesn't produce a startup click.
  double x1 = samples.front();
  double x2 = samples.front();
  double y1 = 0.0;
  double y2 = 0.0;
  for (float& sample : samples) {
    const double x0 = sample;
    const double y0 = b0 * x0 + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
    x2 = x1;
    x1 = x0;
    y2 = y1;
    y1 = y0;
    sample = static_cast<float>(y0);
  }
}

double rootMeanSquare(const std::vector<float>& samples) {
  if (samples.empty()) {
    return 0.0;
  }
  double sumSquares = 0.0;
  for (const float sample : samples) {
    sumSquares += static_cast<double>(sample) * sample;
  }
  return std::sqrt(sumSquares / static_cast<double>(samples.size()));
}

std::vector<float> trimSilence(const std::vector<float>& samples, int sampleRate) {
  const auto frameSize = static_cast<std::size_t>(std::max(1, sampleRate / 50)); // 20 ms
  const std::size_t frameCount = samples.size() / frameSize;
  constexpr std::size_t kMinSpeechFrames = 3; // 60 ms: longer than a key click
  if (frameCount < kMinSpeechFrames + 1) {
    return samples;
  }

  std::vector<double> frameRms(frameCount);
  for (std::size_t frame = 0; frame < frameCount; ++frame) {
    double sumSquares = 0.0;
    for (std::size_t i = frame * frameSize; i < (frame + 1) * frameSize; ++i) {
      sumSquares += static_cast<double>(samples[i]) * samples[i];
    }
    frameRms[frame] = std::sqrt(sumSquares / static_cast<double>(frameSize));
  }

  std::vector<double> sorted = frameRms;
  std::sort(sorted.begin(), sorted.end());
  const double noiseFloor = sorted[sorted.size() / 10];
  const double loudest = sorted.back();
  // ~12 dB over the noise floor, but never more than ~16 dB under the loudest frame so a clip
  // that is speech end to end (no quiet frames to estimate noise from) is left alone.
  const double threshold = std::min(std::max(noiseFloor * 4.0, 0.0015), loudest * 0.15);

  const auto runStartsAt = [&](std::size_t frame) {
    for (std::size_t k = 0; k < kMinSpeechFrames; ++k) {
      if (frameRms[frame + k] <= threshold) {
        return false;
      }
    }
    return true;
  };

  std::size_t firstFrame = frameCount;
  for (std::size_t frame = 0; frame + kMinSpeechFrames <= frameCount; ++frame) {
    if (runStartsAt(frame)) {
      firstFrame = frame;
      break;
    }
  }
  if (firstFrame == frameCount) {
    return samples;
  }
  std::size_t lastFrame = firstFrame + kMinSpeechFrames - 1;
  for (std::size_t frame = frameCount - kMinSpeechFrames + 1; frame-- > firstFrame;) {
    if (runStartsAt(frame)) {
      lastFrame = frame + kMinSpeechFrames - 1;
      break;
    }
  }

  const auto margin = static_cast<std::size_t>(sampleRate / 4); // 250 ms
  const std::size_t begin = firstFrame * frameSize > margin ? firstFrame * frameSize - margin : 0;
  const std::size_t end = std::min(samples.size(), (lastFrame + 1) * frameSize + margin);
  if (begin == 0 && end == samples.size()) {
    return samples;
  }
  return {samples.begin() + static_cast<std::ptrdiff_t>(begin),
          samples.begin() + static_cast<std::ptrdiff_t>(end)};
}

} // namespace e2c::infrastructure::voice
