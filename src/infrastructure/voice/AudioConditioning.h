#pragma once

#include <vector>

namespace e2c::infrastructure::voice {

// DSP helpers that turn raw microphone audio into a clean 16 kHz mono clip for whisper. Kept
// free of Qt Multimedia so they can be unit-tested on synthetic signals.

constexpr int kWhisperSampleRate = 16000;

// Resamples mono PCM to 16 kHz. When downsampling (the common 44.1/48 kHz device case) the
// input is low-passed below the 8 kHz output Nyquist first; plain linear interpolation folds
// everything above 8 kHz (fans, hiss, sibilance harmonics) back into the speech band as noise.
std::vector<float> resampleTo16kHz(const std::vector<float>& input, int inputRate);

// In-place 2nd-order Butterworth high-pass. Strips DC offset (which otherwise inflates the RMS
// silence gate), handling rumble, wind and most mains hum while leaving voiced speech intact.
void applyHighPass(std::vector<float>& samples, int sampleRate, double cutoffHz = 80.0);

double rootMeanSquare(const std::vector<float>& samples);

// Drops leading/trailing non-speech (the gap between pressing push-to-talk and speaking, and
// after the last word), which is where whisper hallucinates filler text. Speech onset is the
// first run of >= 60 ms clearly above the clip's own noise floor, so a key click alone doesn't
// count. A margin is kept around the speech for soft consonants. Returns the input unchanged
// when no speech run is found, leaving the decision to the caller's silence gate.
std::vector<float> trimSilence(const std::vector<float>& samples, int sampleRate);

} // namespace e2c::infrastructure::voice
