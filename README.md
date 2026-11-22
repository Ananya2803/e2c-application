# E2C

E2C is a desktop ground control station (GCS) for unmanned vehicles. It connects to UAVs and
USVs over gRPC and gives an operator one window for the map, telemetry, video, missions, swarms
and voice commands. It is written in C++17 with Qt 6 and runs on Linux, macOS and Windows.

## Features

- **Map workspace:** live vehicle positions and headings, go-to-location, and home markers.
- **Missions:** plan waypoint missions on the map, validate them, and upload them to a vehicle.
- **Telemetry and control:** per-vehicle telemetry panel and a control panel whose actions match
  the vehicle type (arm, take off, land, return home and more).
- **Video:** a video workspace with a feed card for each vehicle.
- **Multiple vehicles:** connect, select and disconnect many assets at once from the asset roster.
- **Managed platform servers:** start the ArduPilot or PX4 UAV SDK from the app in Docker, or
  connect to a gRPC server that is already running.
- **Swarm control:** a GCS-side Boids controller for groups of three or more UAVs or USVs.
- **Voice commands:** push-to-talk commands, transcribed locally with whisper.cpp and turned into
  vehicle commands by a local LLM. Safety-critical commands always need confirmation.

## Requirements

| | Linux | macOS | Windows |
|---|---|---|---|
| Compiler | GCC or Clang with C++17 | Xcode Command Line Tools | Visual Studio 2022+ (*Desktop development with C++*) |
| Qt | 6.10 or newer | 6.10 or newer | 6.10 or newer, MSVC 64-bit |
| Tools | CMake 3.21+, Git | CMake 3.21+, Git | Git for Windows (CMake and Ninja come with Visual Studio) |

Qt needs these modules: Widgets, WebEngine, WebChannel, Positioning, Protobuf, gRPC and
Multimedia. CI builds with Qt 6.11 on Linux and Qt 6.10 on Windows.

gRPC and protobuf don't need to be installed. The build scripts compile a pinned copy into the
repository (see [gRPC toolchain](#grpc-toolchain)).

## Getting started

Clone the repository with its submodules. `proto/` holds the gRPC schemas, and `orchestrator/`
holds the platform SDKs used by managed platform servers.

```bash
git clone --recurse-submodules https://github.com/ProjectRohini/E2C-app.git
cd E2C-app
```

In an existing clone, run `git submodule update --init --recursive`. The build stops with an
error if `proto/` is missing.

### Linux

On Ubuntu 26.04, the distro's Qt is new enough:

```bash
sudo apt update
sudo apt install -y \
  build-essential cmake git autoconf libtool pkg-config \
  qt6-base-dev qt6-webengine-dev qt6-webchannel-dev qt6-positioning-dev \
  qt6-grpc-dev qt6-multimedia-dev
./scripts/build.sh --no-run
./build/debug/e2c
```

On older distros, install Qt with the [Qt online installer](https://www.qt.io/download-qt-installer)
or [aqtinstall](https://github.com/miurahr/aqtinstall), then pass its kit to the build:

```bash
./scripts/build.sh --prefix ~/Qt/6.11.1/gcc_64 --no-run
```

### macOS

```bash
brew install qt cmake
./scripts/build.sh --prefix "$(brew --prefix qt)" --no-run
./build/debug/e2c.app/Contents/MacOS/e2c
```

### Windows

On a fresh machine, run the setup script once from a normal PowerShell prompt:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
```

It installs anything missing, then builds the app and runs the tests:

1. Git for Windows and Visual Studio 2022 Build Tools, through `winget`. Installers that need
   administrator rights show a UAC prompt.
2. Qt 6.10.3 for MSVC with the required modules, into `C:\Qt`, through aqtinstall in a private
   Python environment under `.deps\tools`.
3. The submodules, the pinned gRPC toolchain, and a Debug build with tests.

Steps that are already done are skipped, so running it again is safe. Options:

| Option | Effect |
|---|---|
| `-Release` | Set up and build Release instead of Debug |
| `-WithWhisper` | Also build whisper.cpp for voice commands |
| `-QtDir D:\Qt` | Install Qt somewhere else |
| `-SkipBuild` | Install requirements only |
| `-CheckOnly` | Report what is installed without changing anything |

After setup, build and run with:

```powershell
.\scripts\build.ps1 -NoRun        # Debug build and tests
.\scripts\build.ps1               # same, then launch the app
.\scripts\build.ps1 -Release      # Release build
.\scripts\build.ps1 -Prefix C:\Qt\6.10.3\msvc2022_64   # use a specific Qt kit
```

<details>
<summary>Manual Windows setup and notes</summary>

Install Visual Studio 2022 or newer with the *Desktop development with C++* workload, Git for
Windows, and Qt for MSVC 64-bit with the Positioning, WebChannel, WebEngine, gRPC and Multimedia
modules:

```powershell
pip install aqtinstall
aqt install-qt windows desktop 6.10.3 win64_msvc2022_64 -O C:\Qt `
  -m qtpositioning qtwebchannel qtwebengine qtgrpc qtmultimedia
```

The scripts load the MSVC environment themselves, so a plain PowerShell prompt works. They find
Qt from `-Prefix`, then `CMAKE_PREFIX_PATH`, then `QT_ROOT_DIR`, then the newest
`C:\Qt\6.x.y\msvc*_64` kit. A kit with every required module wins over a newer one without them.
If PowerShell refuses to run scripts, run
`Set-ExecutionPolicy -Scope CurrentUser RemoteSigned` once.

MSVC can't mix libraries built for the debug and release C++ runtimes, so gRPC (and whisper.cpp)
is installed once per runtime: `.deps\grpc` for Release builds and `.deps\grpc-debug` for Debug
builds. CMake picks the right one. When configuring by hand, use a single-config generator such
as Ninja (`-G Ninja -DCMAKE_BUILD_TYPE=...`); the Visual Studio generator isn't supported.

To run `build\debug\e2c.exe` directly, put the Qt kit's `bin` directory on `PATH` first.
`build.ps1` does this for you when it launches the app.

</details>

## Development

### Build script options

`./scripts/build.sh` configures, builds and runs the tests. It then launches the app unless you
pass `--no-run`. `build.ps1` takes the same options in PowerShell form (`-NoRun`, `-Release`, and
so on).

| Option | Effect |
|---|---|
| `--debug` / `--release` | Build type (default: Debug) |
| `--no-run` | Don't launch the app after building |
| `--no-tests` | Skip the test run |
| `--prefix <path>` | Qt kit to build against (sets `CMAKE_PREFIX_PATH`) |
| `--build-dir <path>` | Build directory (default: `build/<build type>`) |
| `--jobs <count>` | Parallel build jobs |
| `--no-grpc-setup` | Don't build the pinned gRPC toolchain when it's missing |

After each build, `compile_commands.json` is linked into the repository root for editors and
clangd. The link is ignored by Git.

### Tests

Tests use Qt Test and run headless (`QT_QPA_PLATFORM=offscreen`). Each file in `tests/unit/`
and `tests/ui/` is its own executable and CTest test. To add one, put the `.cpp` in the right
folder and list it in `E2C_TEST_SOURCES` in `tests/CMakeLists.txt`.

```bash
ctest --test-dir build/debug --output-on-failure          # all tests
ctest --test-dir build/debug -R TelemetryUtilsTests -V    # one test
```

### Formatting and the commit hook

Code is formatted with clang-format 21.1.6 (LLVM style, 2-space indent, 100 columns). Install
that version with `pip install clang-format==21.1.6` so local output matches CI.

```bash
./scripts/lint.sh --staged    # format staged files and restage them
./scripts/lint.sh --all       # format every tracked C/C++ file
```

Turn on the repository's commit hook once per clone:

```bash
git config core.hooksPath .githooks
```

The hook formats staged files, then builds and runs the tests, and it blocks the commit if any
step fails. On Windows it runs in Git Bash and builds with `build.ps1`.

### Continuous integration

`.github/workflows/build-checks.yml` runs on pull requests and on pushes to `dev` and `main`:

- **Ubuntu:** checks formatting, then builds and runs the tests.
- **Windows:** builds, tests and packages a Release build with MSVC.

Both jobs use prebuilt gRPC instead of compiling the pinned toolchain, which would take hours on
a hosted runner. A second workflow deletes a pull request's branch after it merges, except `main`
and `dev`.

### Branches and releases

- `main` holds released code and `dev` is where work is integrated.
- Branch features and fixes off `dev`, named like `feat/...` or `fix/...`, and open the pull
  request into `dev`. Merge once CI passes.
- To release, open a pull request from `dev` into `main` and bump `VERSION` in
  `CMakeLists.txt` in it. After it merges, tag the merge commit `vX.Y.Z` and publish a GitHub
  release.
- For an urgent fix to a release, branch off `main`, merge into `main`, tag a patch release,
  then merge `main` back into `dev`.

## gRPC toolchain

E2C builds against a pinned gRPC (`v1.76.0`) installed inside the repository at `.deps/grpc`.
gRPC is built with its own protobuf, abseil, re2, c-ares, BoringSSL and zlib, all as static
libraries. The app therefore links none of them from the system, and Homebrew or distro upgrades
can't break a build.

`build.sh` builds the toolchain automatically the first time; this takes a while. To manage it
yourself:

```bash
./scripts/setup-grpc.sh            # build or refresh
./scripts/setup-grpc.sh --clean    # rebuild from scratch
./scripts/setup-grpc.sh --remove   # delete it
```

Without `.deps/grpc`, CMake falls back to a system-installed gRPC and protobuf and prints a
warning; CI uses this fallback. `build.sh` and `release.sh` also throw away a CMake cache that
points at paths that no longer exist, such as a removed macOS SDK or Homebrew keg, and configure
again.

## Managed platform servers

The **Add Asset** dialog can build and start the pinned ArduPilot or PX4 UAV SDK from the
`orchestrator/` submodule. This needs Docker Desktop, OrbStack or Docker Engine, running and
usable by your user without `sudo`. **Connect to existing server** works without Docker, for any
asset type, including USV and UUV.

- UDP assets expose the chosen MAVLink port, and E2C picks a free local gRPC port.
- On Linux, serial assets map the chosen device into the SDK container.
- On macOS, the first serial asset installs MAVProxy 1.8.74 into a private Python environment in
  the app's data folder. This needs Python 3 and network access once.
- On Windows, serial assets aren't supported yet, because Docker Desktop can't pass serial ports
  into containers.

Set `E2C_ORCHESTRATOR_DIR` to use a different orchestrator checkout. Containers started by E2C
are labelled and managed separately from the orchestrator's own `docker compose up` stack.

## Voice commands

Hold **F9** (or the mic button in the top bar), say a command such as "arm falcon one and take
off to twenty meters", and release. [whisper.cpp](https://github.com/ggml-org/whisper.cpp)
transcribes speech on your machine, and a local LLM served by [Ollama](https://ollama.com) turns
the text into vehicle commands.

Arm, disarm, take off, land, go-to, return home and mission start always show a confirmation
card before anything is sent. A card left unanswered is rejected after 30 seconds. You can also
type commands into the Voice Assistant panel, without a microphone.

```bash
./scripts/setup-whisper.sh --model large-v3-turbo-q5_0   # build whisper.cpp and fetch a model
ollama pull qwen2.5:7b-instruct                           # on the machine that serves the LLM
ollama serve
```

- whisper.cpp uses Metal on macOS, CUDA on Linux and Windows when the toolkit is found, and the
  CPU otherwise. On CPU-only machines, a smaller model such as `base.en` is much faster.
- On Windows, use `.\scripts\setup-whisper.ps1 -BuildType Debug -Model <name>` for Debug builds,
  and drop `-BuildType` for Release builds.
- Without whisper.cpp, the app still builds and runs, with speech-to-text turned off.
- The gear icon in the Voice Assistant panel sets the Ollama URL and model, the push-to-talk key,
  the microphone and the whisper model. Ollama can run on another machine.

## Swarm control

E2C has a centralized, GCS-side Boids controller for groups of three or more UAVs or USVs of the
same type. It covers group creation, centroid destinations picked on the map, automatic UAV
preparation, formation guidance, return-to-launch monitoring and hold-on-fault behaviour. See
[docs/swarm.md](docs/swarm.md) for behaviour, safety checks, defaults and known limitations.

## Packaging

```bash
./scripts/release.sh      # dist/e2c-<version>-<platform>.tar.gz
.\scripts\release.ps1     # dist\e2c-<version>-windows-x64.zip
```

Both build Release first. On macOS, `release.sh` bundles Qt into the app with `macdeployqt` when
it is installed. On Windows, the zip includes Qt, Qt WebEngine and the MSVC runtime, so it runs on
machines without either. The version comes from `project(... VERSION ...)` in `CMakeLists.txt`.
`release.sh` takes `--prefix`, `--build-dir`, `--dist-dir`, `--jobs` and `--clean`.

## Project layout

```text
src/
├── app/              composition root: main.cpp and wiring only
├── domain/           business types: assets, missions, navigation, swarm
├── application/      use-case contracts and orchestration: vehicle, platform, swarm, voice
├── infrastructure/   external boundaries: gRPC vehicle client, Docker runtime, whisper
├── ui/               Qt Widgets: main window, panels, dialogs, widgets, shell, theme, voice
└── resources/        shipped assets such as icons
tests/
├── unit/             logic: domain, telemetry, missions, swarm, voice, platform
├── ui/               widget and shell checks
└── helpers/          shared test utilities
proto/                gRPC schemas (submodule)
orchestrator/         platform SDKs for managed servers (submodule)
scripts/              build, setup, lint and release scripts
cmake/                gRPC and whisper.cpp discovery
docs/                 design notes
```

Namespaces follow the folders: `e2c::<layer>::<area>`, for example `e2c::ui::panels`. Most code
builds into the `e2c_ui` static library, and the `e2c` executable is `app/main.cpp` linked against
it. Register new `.cpp` and `.h` files in `E2C_LIBRARY_SOURCES` or `E2C_LIBRARY_HEADERS` in
`src/CMakeLists.txt`.

Layers may only depend inward:

- `app` may use everything.
- `ui` uses `application` and `domain`.
- `application` uses `domain` and interfaces that `infrastructure` implements.
- `infrastructure` uses `domain` and application contracts.
- `domain` depends on as little as possible.

Protocol parsing doesn't belong in widgets, and UI formatting doesn't belong in the domain.
Create new folders only when you add real files to them.
