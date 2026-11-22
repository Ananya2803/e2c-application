#include "infrastructure/voice/TranscriptFilters.h"

#include <QRegularExpression>
#include <QSet>
#include <QStringList>

#include <algorithm>

namespace e2c::infrastructure::voice {

namespace {

QString normalizedWord(const QString& word) {
  QString normalized;
  normalized.reserve(word.size());
  for (const QChar character : word) {
    if (character.isLetterOrNumber()) {
      normalized.append(character.toLower());
    }
  }
  return normalized;
}

QStringList normalizedWords(const QString& text) {
  QStringList words;
  for (const QString& word : text.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts)) {
    const QString normalized = normalizedWord(word);
    if (!normalized.isEmpty()) {
      words.append(normalized);
    }
  }
  return words;
}

bool isNumberToken(const QString& normalized) {
  static const QSet<QString> kDigitWords = {"zero", "oh",  "one",   "two",   "three", "four",
                                            "five", "six", "seven", "eight", "nine"};
  if (kDigitWords.contains(normalized)) {
    return true;
  }
  return !normalized.isEmpty() && std::all_of(normalized.begin(), normalized.end(),
                                              [](QChar character) { return character.isDigit(); });
}

// Collapses a phrase of up to six words repeated three or more times in a row to a single
// copy. A lone repeated number is left alone: "one one one" can be a spoken callsign digit run.
QStringList collapseRepetitions(const QStringList& words) {
  QStringList normalized;
  normalized.reserve(words.size());
  for (const QString& word : words) {
    normalized.append(normalizedWord(word));
  }

  QStringList output;
  qsizetype i = 0;
  const qsizetype count = words.size();
  while (i < count) {
    bool collapsed = false;
    for (qsizetype length = std::min<qsizetype>(6, (count - i) / 3); length >= 1; --length) {
      if (length == 1 && isNumberToken(normalized[i])) {
        continue;
      }
      qsizetype repeats = 1;
      while (i + (repeats + 1) * length <= count &&
             std::equal(normalized.begin() + i, normalized.begin() + i + length,
                        normalized.begin() + i + repeats * length)) {
        ++repeats;
      }
      if (repeats >= 3) {
        // Keep the final copy: it carries the sentence's closing punctuation.
        const qsizetype lastCopy = i + (repeats - 1) * length;
        output.append(words.mid(lastCopy, length));
        i += repeats * length;
        collapsed = true;
        break;
      }
    }
    if (!collapsed) {
      output.append(words[i]);
      ++i;
    }
  }
  return output;
}

} // namespace

QString cleanWhisperTranscript(const QString& text, const QString& initialPrompt) {
  static const QRegularExpression kAnnotations(
      QStringLiteral("\\[[^\\]]*\\]|\\([^)]*\\)|\\*[^*]*\\*|[♪♫]+"));
  QString cleaned = text;
  cleaned.replace(kAnnotations, " ");

  const QStringList words =
      collapseRepetitions(cleaned.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts));
  cleaned = words.join(' ').trimmed();

  const QStringList spoken = normalizedWords(cleaned);
  if (spoken.isEmpty()) {
    return {};
  }

  static const QSet<QString> kFillerPhrases = {"you",
                                               "thank you",
                                               "thanks",
                                               "thank you very much",
                                               "thank you so much",
                                               "thanks for watching",
                                               "thank you for watching",
                                               "thank you so much for watching",
                                               "please subscribe",
                                               "subscribe",
                                               "bye",
                                               "bye bye",
                                               "goodbye"};
  const QString joined = spoken.join(' ');
  if (kFillerPhrases.contains(joined)) {
    return {};
  }

  // Prompt echo: a long run copied straight out of the prompt. Real commands are short, so
  // matching a single example sentence (which an operator may well say verbatim) is allowed.
  const QStringList promptWords = normalizedWords(initialPrompt);
  if (!promptWords.isEmpty() && spoken.size() >= std::max<qsizetype>(12, promptWords.size() / 2) &&
      (' ' + promptWords.join(' ') + ' ').contains(' ' + joined + ' ')) {
    return {};
  }
  return cleaned;
}

} // namespace e2c::infrastructure::voice
