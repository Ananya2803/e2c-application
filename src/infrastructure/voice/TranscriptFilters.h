#pragma once

#include <QString>

namespace e2c::infrastructure::voice {

// Strips whisper's characteristic failure modes from a raw transcript, returning an empty
// string when nothing real is left:
//  - non-speech annotations anywhere in the text ("[BLANK_AUDIO]", "(wind blowing)", "*cough*");
//  - decoder loops, where a phrase repeats three or more times back to back
//    ("land land land land" -> "land");
//  - stock filler whisper emits for noise ("Thank you.", "Thanks for watching!", "you");
//  - the initial prompt echoed back verbatim, which happens on unintelligible audio.
QString cleanWhisperTranscript(const QString& text, const QString& initialPrompt = {});

} // namespace e2c::infrastructure::voice
