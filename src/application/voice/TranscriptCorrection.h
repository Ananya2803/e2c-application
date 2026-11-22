#pragma once

#include <QString>
#include <QStringList>

namespace e2c::application::voice {

// Replaces near-miss renderings of known callsigns in a speech transcript with the exact
// callsign, so the LLM sees "FALCON-1" rather than "Falcon won" or "falcon one".
// Callsign words match with a small edit distance (exact for words of three letters or
// fewer); callsign numbers match digits, number words up to twenty, digit-by-digit runs
// ("one two" for 12) and the common homophones ("won", "too", "for", "ate"). Purely numeric
// callsigns are never snapped. When several callsigns fit, the closest one wins.
QString snapCallsigns(const QString& transcript, const QStringList& callsigns);

// Whisper's initial prompt. Written as a sample transcript in the expected style rather than
// as a word list: whisper treats the prompt as preceding speech, so example commands bias it
// towards the command vocabulary, the exact callsign spellings, and digits for numbers.
QString buildTranscriptionPrompt(const QStringList& callsigns);

} // namespace e2c::application::voice
