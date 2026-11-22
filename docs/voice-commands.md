# Voice commands

Hold **F9** (or the mic button in the top bar), say a command such as *"arm falcon one and take
off to twenty meters"*, and release.

[whisper.cpp](https://github.com/ggml-org/whisper.cpp) transcribes your speech on your machine.
A local LLM served by [Ollama](https://ollama.com) then turns the text into vehicle commands,
using tool calling. You can also type commands into the Voice Assistant panel, so no microphone
is needed.

## Safety

Arm, disarm, take off, land, go-to, return home and mission start always show a confirmation
card before anything is sent to a vehicle. A card left unanswered is rejected after 30 seconds.

## Setup

```bash
./scripts/setup-whisper.sh --model large-v3-turbo-q5_0   # build whisper.cpp and fetch a model
ollama pull qwen2.5:7b-instruct                           # on the machine that serves the LLM
ollama serve
```

On Windows, use `.\scripts\setup-whisper.ps1 -BuildType Debug -Model <name>` for Debug builds,
and drop `-BuildType` for Release builds.

Without whisper.cpp, the app still builds and runs; speech-to-text is off and typed commands still
work.

## Models and hardware

- whisper.cpp uses Metal on macOS, and CUDA on Linux and Windows when the toolkit is found.
  Otherwise it runs on the CPU.
- `large-v3-turbo-q5_0` is the most accurate. On CPU-only machines, a smaller model such as
  `base.en` is much faster: `./scripts/setup-whisper.sh --model base.en`.
- Ollama can run on a more powerful machine; point E2C at its URL.

## Recognition accuracy

- Before transcription, the clip is resampled to 16 kHz with an anti-aliasing filter. A high-pass
  filter then removes DC offset and rumble, and the silence before and after the speech is
  trimmed. A push-to-talk key click does not count as speech.
- whisper decodes with beam search. Its prompt is a set of example commands that use the
  connected callsigns, so callsigns come out with the right spelling and numbers come out as
  digits.
- Common whisper hallucinations are dropped: "Thank you.", `[BLANK_AUDIO]`, a phrase repeated in
  a loop, and the prompt read back.
- Misheard callsigns are corrected to the nearest connected callsign before the LLM sees them.
  For example, "Falcon won" and "falcon one" both become `FALCON-1`. Typed commands are left
  as typed.
- Use the playback button in the Voice Assistant panel to hear what the microphone captured.

## Settings

The gear icon in the Voice Assistant panel sets the Ollama URL and model, the push-to-talk key,
the microphone, and the whisper model. The model list shows every model you've downloaded.
Settings are saved under the `voice/*` keys in QSettings.
