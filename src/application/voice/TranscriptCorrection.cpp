#include "application/voice/TranscriptCorrection.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>

#include <algorithm>
#include <optional>
#include <vector>

namespace e2c::application::voice {

namespace {

struct Token {
  QString text; // lowercase, apostrophes removed
  qsizetype start = 0;
  qsizetype end = 0; // exclusive
  bool digits = false;
};

std::vector<Token> tokenize(const QString& text) {
  static const QRegularExpression kTokenPattern(QStringLiteral("[\\p{L}']+|\\d+"));
  std::vector<Token> tokens;
  auto it = kTokenPattern.globalMatch(text);
  while (it.hasNext()) {
    const auto match = it.next();
    Token token;
    token.text = match.captured().toLower().remove('\'');
    token.start = match.capturedStart();
    token.end = match.capturedEnd();
    if (!token.text.isEmpty()) {
      token.digits = token.text.front().isDigit();
      tokens.push_back(token);
    }
  }
  return tokens;
}

int editDistance(const QString& a, const QString& b) {
  std::vector<int> previous(static_cast<std::size_t>(b.size() + 1));
  std::vector<int> current(previous.size());
  for (qsizetype j = 0; j <= b.size(); ++j) {
    previous[static_cast<std::size_t>(j)] = static_cast<int>(j);
  }
  for (qsizetype i = 1; i <= a.size(); ++i) {
    current[0] = static_cast<int>(i);
    for (qsizetype j = 1; j <= b.size(); ++j) {
      const int substitution = previous[static_cast<std::size_t>(j - 1)] + (a[i - 1] != b[j - 1]);
      current[static_cast<std::size_t>(j)] =
          std::min({previous[static_cast<std::size_t>(j)] + 1,
                    current[static_cast<std::size_t>(j - 1)] + 1, substitution});
    }
    std::swap(previous, current);
  }
  return previous.back();
}

int allowedEdits(const QString& word) {
  if (word.size() <= 3) {
    return 0;
  }
  return word.size() <= 5 ? 1 : 2;
}

QString stripLeadingZeros(const QString& digits) {
  qsizetype first = 0;
  while (first + 1 < digits.size() && digits[first] == '0') {
    ++first;
  }
  return digits.mid(first);
}

struct DigitWord {
  QString digit;
  int cost = 0; // 1 for homophones, so a literal number wins a tie
};

// A single spoken digit. "to" is deliberately not a homophone of "two": "falcon to the
// waypoint" is far more common than whisper mishearing "two".
std::optional<DigitWord> spokenDigit(const Token& token, bool allowOh) {
  if (token.digits) {
    if (token.text.size() == 1) {
      return DigitWord{token.text, 0};
    }
    return std::nullopt;
  }
  static const QHash<QString, DigitWord> kDigits = {
      {"zero", {"0", 0}},  {"one", {"1", 0}},  {"two", {"2", 0}}, {"three", {"3", 0}},
      {"four", {"4", 0}},  {"five", {"5", 0}}, {"six", {"6", 0}}, {"seven", {"7", 0}},
      {"eight", {"8", 0}}, {"nine", {"9", 0}}, {"won", {"1", 1}}, {"too", {"2", 1}},
      {"for", {"4", 1}},   {"fore", {"4", 1}}, {"ate", {"8", 1}}};
  if (allowOh && token.text == "oh") {
    return DigitWord{"0", 0};
  }
  const auto it = kDigits.constFind(token.text);
  if (it == kDigits.constEnd()) {
    return std::nullopt;
  }
  return *it;
}

std::optional<int> numberWordValue(const QString& word) {
  static const QHash<QString, int> kValues = {
      {"ten", 10},     {"eleven", 11},  {"twelve", 12},    {"thirteen", 13}, {"fourteen", 14},
      {"fifteen", 15}, {"sixteen", 16}, {"seventeen", 17}, {"eighteen", 18}, {"nineteen", 19},
      {"twenty", 20},  {"thirty", 30},  {"forty", 40},     {"fifty", 50},    {"sixty", 60},
      {"seventy", 70}, {"eighty", 80},  {"ninety", 90}};
  const auto it = kValues.constFind(word);
  return it == kValues.constEnd() ? std::nullopt : std::optional<int>(*it);
}

struct Step {
  std::size_t consumed = 0;
  int cost = 0;
};

// Ways the transcript at `position` can spell the callsign number `digits`.
std::vector<Step> matchNumber(const std::vector<Token>& tokens, std::size_t position,
                              const QString& digits) {
  std::vector<Step> steps;
  if (position >= tokens.size()) {
    return steps;
  }
  const QString value = stripLeadingZeros(digits);
  const Token& first = tokens[position];

  if (first.digits && stripLeadingZeros(first.text) == value) {
    steps.push_back({1, 0});
  }
  if (const auto digit = spokenDigit(first, false); digit && digit->digit == value) {
    steps.push_back({1, digit->cost});
  }
  if (const auto number = numberWordValue(first.text)) {
    if (QString::number(*number) == value) {
      steps.push_back({1, 0});
    }
    // "twenty one"
    if (*number >= 20 && *number % 10 == 0 && position + 1 < tokens.size()) {
      const auto unit = spokenDigit(tokens[position + 1], false);
      if (unit && unit->digit != "0" && QString::number(*number + unit->digit.toInt()) == value) {
        steps.push_back({2, unit->cost});
      }
    }
  }
  // Digit by digit: "one two" -> 12, "zero one" / "oh one" -> 01.
  QString run;
  int runCost = 0;
  for (std::size_t i = position; i < tokens.size() && run.size() < digits.size(); ++i) {
    const auto digit = spokenDigit(tokens[i], true);
    if (!digit) {
      break;
    }
    run += digit->digit;
    runCost += digit->cost;
    if (run.size() >= 2 && run == digits) {
      steps.push_back({i - position + 1, runCost});
    }
  }
  return steps;
}

// Ways the transcript at `position` can spell the callsign word `word`: one token, or two
// tokens whisper split apart ("sea hawk" for SEAHAWK).
std::vector<Step> matchWord(const std::vector<Token>& tokens, std::size_t position,
                            const QString& word) {
  std::vector<Step> steps;
  const int allowed = allowedEdits(word);
  QString joined;
  for (std::size_t length = 1; length <= 2 && position + length <= tokens.size(); ++length) {
    const Token& token = tokens[position + length - 1];
    if (token.digits) {
      break;
    }
    joined += token.text;
    const int distance = editDistance(joined, word);
    if (distance <= allowed) {
      steps.push_back({length, distance + static_cast<int>(length) - 1});
    }
  }
  return steps;
}

struct Match {
  std::size_t consumed = 0;
  int cost = 0;
};

std::optional<Match> matchCallsign(const std::vector<Token>& callsignTokens,
                                   std::size_t callsignIndex, const std::vector<Token>& tokens,
                                   std::size_t position) {
  if (callsignIndex == callsignTokens.size()) {
    return Match{0, 0};
  }
  const Token& part = callsignTokens[callsignIndex];
  const std::vector<Step> steps = part.digits ? matchNumber(tokens, position, part.text)
                                              : matchWord(tokens, position, part.text);
  std::optional<Match> best;
  for (const Step& step : steps) {
    const auto rest =
        matchCallsign(callsignTokens, callsignIndex + 1, tokens, position + step.consumed);
    if (!rest) {
      continue;
    }
    const Match candidate{step.consumed + rest->consumed, step.cost + rest->cost};
    if (!best || candidate.cost < best->cost ||
        (candidate.cost == best->cost && candidate.consumed > best->consumed)) {
      best = candidate;
    }
  }
  return best;
}

} // namespace

QString snapCallsigns(const QString& transcript, const QStringList& callsigns) {
  struct Candidate {
    QString callsign;
    std::vector<Token> tokens;
  };
  std::vector<Candidate> candidates;
  for (const QString& callsign : callsigns) {
    std::vector<Token> parts = tokenize(callsign);
    const bool hasWord =
        std::any_of(parts.begin(), parts.end(), [](const Token& part) { return !part.digits; });
    if (hasWord) {
      candidates.push_back({callsign, std::move(parts)});
    }
  }
  if (candidates.empty()) {
    return transcript;
  }

  const std::vector<Token> tokens = tokenize(transcript);
  QString output;
  qsizetype copiedUpTo = 0;
  std::size_t position = 0;
  while (position < tokens.size()) {
    const Candidate* bestCandidate = nullptr;
    Match best;
    for (const Candidate& candidate : candidates) {
      const auto match = matchCallsign(candidate.tokens, 0, tokens, position);
      if (!match) {
        continue;
      }
      // Longest spelling first (FALCON-12 over FALCON-1 for "falcon one two"), then closest.
      if (bestCandidate == nullptr || match->consumed > best.consumed ||
          (match->consumed == best.consumed && match->cost < best.cost)) {
        bestCandidate = &candidate;
        best = *match;
      }
    }
    if (bestCandidate == nullptr) {
      ++position;
      continue;
    }
    const qsizetype start = tokens[position].start;
    const qsizetype end = tokens[position + best.consumed - 1].end;
    output += transcript.mid(copiedUpTo, start - copiedUpTo);
    output += bestCandidate->callsign;
    copiedUpTo = end;
    position += best.consumed;
  }
  output += transcript.mid(copiedUpTo);
  return output;
}

QString buildTranscriptionPrompt(const QStringList& callsigns) {
  QStringList names;
  for (const QString& callsign : callsigns) {
    const QString trimmed = callsign.trimmed();
    if (!trimmed.isEmpty() && !names.contains(trimmed)) {
      names.append(trimmed);
    }
  }
  // Whisper keeps only the last ~224 prompt tokens; stay well inside that.
  constexpr qsizetype kMaxNames = 12;
  names = names.mid(0, kMaxNames);

  const QStringList addressedCommands = {
      "arm and take off to 20 meters.",
      "land.",
      "return home.",
      "hold position.",
      "go to 47.3977, 8.5456 at 30 meters.",
      "start the mission.",
      "disarm.",
  };
  const QStringList generalCommands = {
      "Pause the mission.",
      "Resume the mission.",
      "What's the battery status?",
  };

  QStringList sentences;
  if (names.isEmpty()) {
    for (const QString& command : addressedCommands) {
      sentences.append(command.at(0).toUpper() + command.mid(1));
    }
  } else {
    for (qsizetype i = 0; i < addressedCommands.size(); ++i) {
      sentences.append(QString("%1, %2").arg(names[i % names.size()], addressedCommands[i]));
    }
    for (qsizetype i = addressedCommands.size(); i < names.size(); ++i) {
      sentences.append(QString("%1, status?").arg(names[i]));
    }
  }
  sentences.append(generalCommands);
  return sentences.join(' ');
}

} // namespace e2c::application::voice
