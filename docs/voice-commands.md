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

## Settings

The gear icon in the Voice Assistant panel sets the Ollama URL and model, the push-to-talk key,
the microphone, and the whisper model. The model list shows every model you've downloaded.
Settings are saved under the `voice/*` keys in QSettings.
