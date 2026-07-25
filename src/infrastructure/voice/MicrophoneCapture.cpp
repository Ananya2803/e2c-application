#include "infrastructure/voice/MicrophoneCapture.h"

#include <QAudioDevice>
#include <QAudioSource>
#include <QDataStream>
#include <QFile>
#include <QIODevice>
#include <QMediaDevices>

#include <algorithm>
#include <cmath>
#include <cstdint>

namespace e2c::infrastructure::voice {

namespace {

constexpr int kTargetSampleRate = 16000;
constexpr int kMaxCaptureSeconds = 30;

QAudioDevice inputDeviceForId(const QString& preferredDeviceId) {
  if (!preferredDeviceId.isEmpty()) {
    for (const auto& device : QMediaDevices::audioInputs()) {
      if (QString::fromUtf8(device.id()) == preferredDeviceId) {
        return device;
      }
    }
  }
  return QMediaDevices::defaultAudioInput();
}

QAudioFormat pickCaptureFormat(const QAudioDevice& device) {
  QAudioFormat format;
  format.setChannelCount(1);
  format.setSampleFormat(QAudioFormat::Float);
  for (const int sampleRate : {kTargetSampleRate, 48000, 44100}) {
    format.setSampleRate(sampleRate);
    if (device.isFormatSupported(format)) {
      return format;
    }
  }
  return device.preferredFormat();
}

std::vector<float> resampleLinear(const std::vector<float>& input, int inputRate,
                                  int outputRate) {
  if (input.empty() || inputRate == outputRate) {
    return input;
  }
  const double ratio = static_cast<double>(inputRate) / outputRate;
  const auto outputSize =
      static_cast<std::size_t>(static_cast<double>(input.size()) / ratio);
  std::vector<float> output;
  output.reserve(outputSize);
  for (std::size_t i = 0; i < outputSize; ++i) {
    const double sourcePosition = static_cast<double>(i) * ratio;
    const auto index = static_cast<std::size_t>(sourcePosition);
    if (index + 1 >= input.size()) {
      output.push_back(input.back());
      break;
    }
    const double fraction = sourcePosition - static_cast<double>(index);
    output.push_back(static_cast<float>((1.0 - fraction) * input[index] +
                                        fraction * input[index + 1]));
  }
  return output;
}

} // namespace

MicrophoneCapture::MicrophoneCapture(QObject* parent) : QObject(parent) {}

void MicrophoneCapture::start(const QString& preferredDeviceId) {
  if (isCapturing()) {
    return;
  }

  const QAudioDevice device = inputDeviceForId(preferredDeviceId);
  if (device.isNull()) {
    emit captureFailed("No audio input device is available.");
    return;
  }

  captureFormat_ = pickCaptureFormat(device);
  if (captureFormat_.sampleFormat() != QAudioFormat::Float &&
      captureFormat_.sampleFormat() != QAudioFormat::Int16) {
    captureFormat_.setSampleFormat(QAudioFormat::Float);
    if (!device.isFormatSupported(captureFormat_)) {
      emit captureFailed(
          QString("Audio device '%1' offers no supported sample format.")
              .arg(device.description()));
      return;
    }
  }

  monoSamples_.clear();
  source_ = new QAudioSource(device, captureFormat_, this);
  ioDevice_ = source_->start();
  if (ioDevice_ == nullptr) {
    emit captureFailed(QString("Failed to open audio device '%1'.").arg(device.description()));
    delete source_;
    source_ = nullptr;
    return;
  }
  connect(ioDevice_, &QIODevice::readyRead, this, &MicrophoneCapture::readAvailableAudio);
}

std::vector<float> MicrophoneCapture::stop() {
  if (!isCapturing()) {
    return {};
  }

  readAvailableAudio();
  source_->stop();
  ioDevice_ = nullptr;
  delete source_;
  source_ = nullptr;

  std::vector<float> samples =
      resampleLinear(monoSamples_, captureFormat_.sampleRate(), kTargetSampleRate);
  monoSamples_.clear();
  lastCapture_ = samples;
  emit levelChanged(0.0F);

  // Whisper hallucinates on near-silence, so gate clips with no usable speech energy and
  // normalize quiet-but-real speech to a healthy level before transcription.
  double sumSquares = 0.0;
  float peak = 0.0F;
  for (const float sample : samples) {
    sumSquares += static_cast<double>(sample) * sample;
    peak = std::max(peak, std::fabs(sample));
  }
  const double rms =
      samples.empty() ? 0.0 : std::sqrt(sumSquares / static_cast<double>(samples.size()));
  if (rms < 0.0015) { // ~-56 dBFS: background hum, not speech
    return {};
  }
  if (peak > 0.0F && peak < 0.9F) {
    const float gain = std::min(0.9F / peak, 10.0F);
    for (float& sample : samples) {
      sample *= gain;
    }
  }
  return samples;
}

bool MicrophoneCapture::writeWavFile(const QString& path,
                                     const std::vector<float>& pcm16kMono) {
  QFile file(path);
  if (!file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
    return false;
  }

  const quint32 dataBytes = static_cast<quint32>(pcm16kMono.size() * sizeof(qint16));
  QByteArray header;
  QDataStream stream(&header, QIODevice::WriteOnly);
  stream.setByteOrder(QDataStream::LittleEndian);
  stream.writeRawData("RIFF", 4);
  stream << quint32(36 + dataBytes);
  stream.writeRawData("WAVEfmt ", 8);
  stream << quint32(16);                    // fmt chunk size
  stream << quint16(1) << quint16(1);       // PCM, mono
  stream << quint32(kTargetSampleRate);     // sample rate
  stream << quint32(kTargetSampleRate * 2); // byte rate
  stream << quint16(2) << quint16(16);      // block align, bits per sample
  stream.writeRawData("data", 4);
  stream << dataBytes;
  file.write(header);

  QByteArray data;
  data.resize(static_cast<qsizetype>(dataBytes));
  auto* out = reinterpret_cast<qint16*>(data.data());
  for (std::size_t i = 0; i < pcm16kMono.size(); ++i) {
    out[i] = static_cast<qint16>(std::clamp(pcm16kMono[i], -1.0F, 1.0F) * 32767.0F);
  }
  file.write(data);
  return true;
}

void MicrophoneCapture::readAvailableAudio() {
  if (ioDevice_ == nullptr) {
    return;
  }
  appendSamples(ioDevice_->readAll());
}

void MicrophoneCapture::appendSamples(const QByteArray& bytes) {
  const int channelCount = std::max(1, captureFormat_.channelCount());
  const auto maxSamples =
      static_cast<std::size_t>(captureFormat_.sampleRate()) * kMaxCaptureSeconds;
  float peak = 0.0F;

  auto pushSample = [&](float value) {
    if (monoSamples_.size() < maxSamples) {
      monoSamples_.push_back(value);
      peak = std::max(peak, std::fabs(value));
    }
  };

  if (captureFormat_.sampleFormat() == QAudioFormat::Float) {
    const auto* samples = reinterpret_cast<const float*>(bytes.constData());
    const auto frameCount = static_cast<std::size_t>(bytes.size()) /
                            (sizeof(float) * static_cast<std::size_t>(channelCount));
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
      float sum = 0.0F;
      for (int channel = 0; channel < channelCount; ++channel) {
        sum += samples[frame * static_cast<std::size_t>(channelCount) +
                       static_cast<std::size_t>(channel)];
      }
      pushSample(sum / static_cast<float>(channelCount));
    }
  } else if (captureFormat_.sampleFormat() == QAudioFormat::Int16) {
    const auto* samples = reinterpret_cast<const std::int16_t*>(bytes.constData());
    const auto frameCount = static_cast<std::size_t>(bytes.size()) /
                            (sizeof(std::int16_t) * static_cast<std::size_t>(channelCount));
    for (std::size_t frame = 0; frame < frameCount; ++frame) {
      float sum = 0.0F;
      for (int channel = 0; channel < channelCount; ++channel) {
        sum += static_cast<float>(samples[frame * static_cast<std::size_t>(channelCount) +
                                          static_cast<std::size_t>(channel)]) /
               32768.0F;
      }
      pushSample(sum / static_cast<float>(channelCount));
    }
  }

  if (peak > 0.0F) {
    emit levelChanged(std::min(peak, 1.0F));
  }
}

} // namespace e2c::infrastructure::voice
