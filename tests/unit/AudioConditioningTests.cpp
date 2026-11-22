#include "infrastructure/voice/AudioConditioning.h"

#include <QtTest/QtTest>

#include <cmath>
#include <cstddef>
#include <vector>

using e2c::infrastructure::voice::applyHighPass;
using e2c::infrastructure::voice::resampleTo16kHz;
using e2c::infrastructure::voice::rootMeanSquare;
using e2c::infrastructure::voice::trimSilence;

namespace {

constexpr double kPi = 3.14159265358979323846;

std::vector<float> sine(double frequencyHz, int sampleRate, double seconds, double amplitude,
                        double offset = 0.0) {
  std::vector<float> samples(static_cast<std::size_t>(seconds * sampleRate));
  for (std::size_t i = 0; i < samples.size(); ++i) {
    samples[i] =
        static_cast<float>(offset + amplitude * std::sin(2.0 * kPi * frequencyHz *
                                                         static_cast<double>(i) / sampleRate));
  }
  return samples;
}

// RMS of the middle half, away from filter start-up and edge effects.
double steadyRms(const std::vector<float>& samples) {
  const std::size_t quarter = samples.size() / 4;
  return rootMeanSquare(std::vector<float>(samples.begin() + static_cast<std::ptrdiff_t>(quarter),
                                           samples.end() - static_cast<std::ptrdiff_t>(quarter)));
}

} // namespace

class AudioConditioningTests : public QObject {
  Q_OBJECT

private slots:
  void resamplePassesSpeechBand_data();
  void resamplePassesSpeechBand();
  void resampleRejectsAliasingContent_data();
  void resampleRejectsAliasingContent();
  void resampleLeaves16kHzUntouched();
  void highPassRemovesDcAndHum();
  void highPassKeepsVoiceBand();
  void trimSilenceCutsDeadAirButKeepsMargin();
  void trimSilenceIgnoresKeyClick();
  void trimSilenceLeavesContinuousSpeechAlone();
};

void AudioConditioningTests::resamplePassesSpeechBand_data() {
  QTest::addColumn<int>("inputRate");
  QTest::newRow("48k") << 48000;
  QTest::newRow("44.1k") << 44100;
}

void AudioConditioningTests::resamplePassesSpeechBand() {
  QFETCH(int, inputRate);
  const auto input = sine(1000.0, inputRate, 1.0, 0.5);
  const auto output = resampleTo16kHz(input, inputRate);
  QCOMPARE(output.size(), std::size_t(16000));
  const double expected = 0.5 / std::sqrt(2.0);
  QVERIFY2(std::abs(steadyRms(output) - expected) < expected * 0.03,
           qPrintable(QString::number(steadyRms(output))));
}

void AudioConditioningTests::resampleRejectsAliasingContent_data() {
  QTest::addColumn<int>("inputRate");
  QTest::addColumn<double>("frequencyHz");
  // Without band-limiting these fold to 6 kHz / 5.6 kHz, inside whisper's speech band.
  QTest::newRow("48k, 10 kHz") << 48000 << 10000.0;
  QTest::newRow("44.1k, 10.4 kHz") << 44100 << 10400.0;
  QTest::newRow("48k, 15 kHz") << 48000 << 15000.0;
}

void AudioConditioningTests::resampleRejectsAliasingContent() {
  QFETCH(int, inputRate);
  QFETCH(double, frequencyHz);
  const auto output = resampleTo16kHz(sine(frequencyHz, inputRate, 1.0, 0.5), inputRate);
  // At least 40 dB below the 0.354 input RMS.
  QVERIFY2(steadyRms(output) < 0.0035, qPrintable(QString::number(steadyRms(output))));
}

void AudioConditioningTests::resampleLeaves16kHzUntouched() {
  const std::vector<float> input = {0.1F, -0.2F, 0.3F};
  QCOMPARE(resampleTo16kHz(input, 16000), input);
  QVERIFY(resampleTo16kHz({}, 48000).empty());
}

void AudioConditioningTests::highPassRemovesDcAndHum() {
  auto dc = std::vector<float>(16000, 0.2F);
  applyHighPass(dc, 16000);
  QVERIFY2(steadyRms(dc) < 1e-4, qPrintable(QString::number(steadyRms(dc))));

  auto hum = sine(50.0, 16000, 2.0, 0.3);
  const double before = steadyRms(hum);
  applyHighPass(hum, 16000);
  QVERIFY(steadyRms(hum) < before * 0.45);
}

void AudioConditioningTests::highPassKeepsVoiceBand() {
  auto voice = sine(300.0, 16000, 1.0, 0.3, 0.1 /* DC bias */);
  applyHighPass(voice, 16000);
  const double expected = 0.3 / std::sqrt(2.0);
  QVERIFY(std::abs(steadyRms(voice) - expected) < expected * 0.05);
}

void AudioConditioningTests::trimSilenceCutsDeadAirButKeepsMargin() {
  // 1 s of faint noise floor, 1 s of "speech", 1 s of noise floor.
  std::vector<float> clip;
  for (int i = 0; i < 16000; ++i) {
    clip.push_back((i % 2 == 0 ? 1.0F : -1.0F) * 0.0005F);
  }
  const auto speech = sine(220.0, 16000, 1.0, 0.3);
  clip.insert(clip.end(), speech.begin(), speech.end());
  for (int i = 0; i < 16000; ++i) {
    clip.push_back((i % 2 == 0 ? 1.0F : -1.0F) * 0.0005F);
  }

  const auto trimmed = trimSilence(clip, 16000);
  // Speech plus 250 ms each side, give or take a 20 ms frame.
  QVERIFY2(trimmed.size() >= 16000 + 2 * 4000 - 320 && trimmed.size() <= 16000 + 2 * 4000 + 640,
           qPrintable(QString::number(trimmed.size())));
}

void AudioConditioningTests::trimSilenceIgnoresKeyClick() {
  // A 10 ms push-to-talk key click, half a second of quiet, then speech.
  std::vector<float> clip(16000 / 100, 0.5F);
  clip.resize(clip.size() + 8000, 0.0005F);
  const std::size_t speechStart = clip.size();
  const auto speech = sine(220.0, 16000, 1.0, 0.3);
  clip.insert(clip.end(), speech.begin(), speech.end());

  const auto trimmed = trimSilence(clip, 16000);
  // The click must be dropped; the clip should start ~250 ms before the speech.
  const std::size_t removed = clip.size() - trimmed.size();
  QVERIFY2(removed >= speechStart - 4000 - 320 && removed <= speechStart - 4000 + 320,
           qPrintable(QString::number(removed)));
}

void AudioConditioningTests::trimSilenceLeavesContinuousSpeechAlone() {
  const auto speech = sine(220.0, 16000, 1.5, 0.3);
  QCOMPARE(trimSilence(speech, 16000).size(), speech.size());
  const std::vector<float> silence(16000, 0.0F);
  QCOMPARE(trimSilence(silence, 16000).size(), silence.size());
}

QTEST_MAIN(AudioConditioningTests)
#include "AudioConditioningTests.moc"
