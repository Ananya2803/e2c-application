// Environment-gated smoke test for the whisper.cpp integration. Skipped unless
// E2C_WHISPER_MODEL points at a GGML model file; real speech can be supplied as raw
// float32 16 kHz mono PCM via E2C_WHISPER_PCM (e.g. produced with ffmpeg -f f32le).
// This keeps CI deterministic while giving developers a one-command hardware check:
//   E2C_WHISPER_MODEL=.deps/whisper-models/ggml-tiny.en.bin \
//   ctest --test-dir build/debug -R WhisperTranscriberSmokeTests -V

#include <QtTest/QtTest>

#ifdef E2C_HAS_WHISPER
#include "infrastructure/voice/WhisperTranscriber.h"

#include <QFile>

#include <optional>
#include <vector>

using e2c::application::voice::TranscriptionResult;
using e2c::infrastructure::voice::WhisperTranscriber;
#endif

class WhisperTranscriberSmokeTests : public QObject {
  Q_OBJECT

private slots:
  void transcribesAudioWhenModelProvided();
};

void WhisperTranscriberSmokeTests::transcribesAudioWhenModelProvided() {
#ifndef E2C_HAS_WHISPER
  QSKIP("Built without whisper.cpp.");
#else
  const QString modelPath = qEnvironmentVariable("E2C_WHISPER_MODEL");
  if (modelPath.isEmpty()) {
    QSKIP("Set E2C_WHISPER_MODEL to run the whisper smoke test.");
  }

  std::vector<float> pcm;
  const QString pcmPath = qEnvironmentVariable("E2C_WHISPER_PCM");
  if (!pcmPath.isEmpty()) {
    QFile pcmFile(pcmPath);
    QVERIFY2(pcmFile.open(QIODevice::ReadOnly), "failed to open E2C_WHISPER_PCM");
    const QByteArray bytes = pcmFile.readAll();
    pcm.resize(static_cast<std::size_t>(bytes.size()) / sizeof(float));
    memcpy(pcm.data(), bytes.constData(), pcm.size() * sizeof(float));
  } else {
    pcm.assign(16000 * 2, 0.0F); // Two seconds of silence still exercises load + inference.
  }

  WhisperTranscriber transcriber(modelPath);
  QVERIFY(transcriber.isReady());

  std::optional<TranscriptionResult> received;
  transcriber.transcribeAsync(std::move(pcm), this,
                              [&received](TranscriptionResult result) { received = result; });

  QTRY_VERIFY_WITH_TIMEOUT(received.has_value(), 120000);
  QVERIFY2(received->ok, qPrintable(received->error));
  qInfo() << "whisper transcription:" << received->text;
  if (!pcmPath.isEmpty()) {
    QVERIFY2(!received->text.isEmpty(), "expected non-empty transcription for speech input");
  }
#endif
}

QTEST_MAIN(WhisperTranscriberSmokeTests)
#include "WhisperTranscriberSmokeTests.moc"
