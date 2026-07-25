#include "infrastructure/voice/MicrophoneCapture.h"

#include <QFile>
#include <QTemporaryDir>
#include <QtTest/QtTest>

#include <cstdint>
#include <vector>

using e2c::infrastructure::voice::MicrophoneCapture;

class MicrophoneCaptureTests : public QObject {
  Q_OBJECT

private slots:
  void writeWavFileProducesValidPcmWav();
};

void MicrophoneCaptureTests::writeWavFileProducesValidPcmWav() {
  QTemporaryDir tempDir;
  QVERIFY(tempDir.isValid());
  const QString wavPath = tempDir.filePath("capture.wav");

  const std::vector<float> pcm = {0.0F, 0.5F, -0.5F, 1.0F, -1.0F, 2.0F /* clamped */};
  QVERIFY(MicrophoneCapture::writeWavFile(wavPath, pcm));

  QFile file(wavPath);
  QVERIFY(file.open(QIODevice::ReadOnly));
  const QByteArray bytes = file.readAll();
  QCOMPARE(bytes.size(), qsizetype(44 + pcm.size() * 2));

  QCOMPARE(bytes.mid(0, 4), QByteArray("RIFF"));
  QCOMPARE(bytes.mid(8, 8), QByteArray("WAVEfmt "));
  QCOMPARE(bytes.mid(36, 4), QByteArray("data"));

  const auto* header = reinterpret_cast<const uchar*>(bytes.constData());
  const auto sampleRate = quint32(header[24]) | quint32(header[25]) << 8 |
                          quint32(header[26]) << 16 | quint32(header[27]) << 24;
  QCOMPARE(sampleRate, quint32(16000));
  QCOMPARE(quint16(header[22]) | quint16(header[23]) << 8, 1); // mono
  QCOMPARE(quint16(header[34]) | quint16(header[35]) << 8, 16); // bits per sample

  const auto* samples = reinterpret_cast<const std::int16_t*>(bytes.constData() + 44);
  QCOMPARE(samples[0], std::int16_t(0));
  QCOMPARE(samples[1], std::int16_t(16383));  // 0.5 * 32767 truncated
  QCOMPARE(samples[2], std::int16_t(-16383));
  QCOMPARE(samples[3], std::int16_t(32767));
  QCOMPARE(samples[4], std::int16_t(-32767));
  QCOMPARE(samples[5], std::int16_t(32767)); // out-of-range input clamped
}

QTEST_MAIN(MicrophoneCaptureTests)
#include "MicrophoneCaptureTests.moc"
