# E2C

## Requirements

- Qt 6
- CMake 3.21+
- A C++17 compiler
- Git

The protobuf schemas and platform orchestrator come from root git submodules. After cloning the
repo, fetch them and the orchestrator's nested SDKs with:

```bash
git submodule update --init --recursive
```

## UI-managed platform servers

The Add Asset dialog can build and start the pinned ArduPilot or PX4 UAV SDK directly from the
`orchestrator/` submodule. This requires Docker Desktop, OrbStack, or Docker Engine to be running
and accessible to the signed-in user without `sudo`. Existing remote gRPC endpoints remain
available through **Connect to existing server**, including for USV and UUV assets.

Managed UDP assets expose the selected MAVLink port and allocate a local gRPC port automatically.
Linux serial assets map the selected device into the SDK container. On macOS, E2C creates an
isolated application-data Python environment and installs MAVProxy 1.8.74 when serial forwarding
is first requested; Python 3 and network access are required for that one-time setup.

Set `E2C_ORCHESTRATOR_DIR` to use another compatible orchestrator checkout. Otherwise E2C uses a
saved path or the pinned development submodule. Containers started by the UI are labeled and
managed separately from the orchestrator's existing `docker compose up` stack.

## Local gRPC Toolchain

This repo now uses a repo-local gRPC + protobuf toolchain instead of asking you
to install gRPC globally.

- The local install prefix defaults to `.deps/grpc`
- The gRPC source checkout lives under `.deps/src/grpc`
- The local gRPC build tree lives under `.deps/build/grpc`
- The pinned gRPC tag is `v1.76.0`

Bootstrap or refresh the local toolchain with:

```bash
./scripts/setup-grpc.sh
```

Remove the local toolchain cleanly with:

```bash
./scripts/setup-grpc.sh --remove
```

Rebuild it from scratch with:

```bash
./scripts/setup-grpc.sh --clean
```

The local toolchain builds gRPC together with its pinned protobuf, abseil, re2,
c-ares, BoringSSL and zlib, all as static libraries. The app therefore links none
of those from the system, so Homebrew (or distro) upgrades of gRPC, protobuf,
abseil or OpenSSL cannot break an existing build. `./scripts/build.sh` runs
`setup-grpc.sh` automatically when the toolchain is missing (pass
`--no-grpc-setup` to skip it; it is also skipped when `CI` is set, where the
distro packages are used). Without `.deps/grpc`, CMake falls back to the system
packages and prints a warning.

`build.sh` and `release.sh` also discard a CMake cache that references paths
that no longer exist (a removed macOS SDK after an Xcode update, or a deleted
Homebrew keg) and reconfigure from scratch.

## Build on macOS

```bash
./scripts/build.sh --no-run
```

To regenerate `compile_commands.json` locally for editor tooling, configure your
build directory with `CMAKE_EXPORT_COMPILE_COMMANDS=ON` instead of committing a
repo-root symlink with machine-specific absolute paths. For example:

```bash
cmake -S . -B build/debug -DCMAKE_EXPORT_COMPILE_COMMANDS=ON
```

Then point your editor at the generated file in the build directory, or create
your own local symlink outside version control if you want one.

## Run on macOS

```bash
./build/debug/e2c.app/Contents/MacOS/e2c
```

If your Qt installation is not on the default CMake search path:

```bash
./scripts/build.sh --prefix /opt/homebrew/opt/qt --no-run
```

## Build on Linux

Example for Ubuntu or Debian:

```bash
sudo apt update
sudo apt install -y \
  autoconf \
  build-essential \
  cmake \
  git \
  libtool \
  pkg-config \
  qt6-base-dev \
  qt6-webengine-dev
./scripts/build.sh --no-run
```

## Run on Linux

```bash
./build/debug/e2c
```

If Qt 6 is installed in a custom location:

```bash
./scripts/build.sh --prefix /path/to/qt --no-run
```

## Build on Windows

Windows builds use MSVC and Ninja through PowerShell scripts that mirror the bash ones
(`build.ps1`, `setup-grpc.ps1`, `setup-whisper.ps1`, `release.ps1`). They work in Windows
PowerShell 5.1 and PowerShell 7.

### One-step setup

On a fresh machine, clone the repository and run the setup script once from a normal
PowerShell prompt:

```powershell
git clone --recurse-submodules https://github.com/ProjectRohini/E2C-app.git
cd E2C-app
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
```

It installs whatever is missing, then builds the app and runs the tests:

1. Git for Windows and Visual Studio 2022 Build Tools with the *Desktop development with C++*
   workload (through `winget`; installers that need administrator rights show a UAC prompt).
2. Qt 6.10.3 for MSVC with the modules listed below, into `C:\Qt` through
   [aqtinstall](https://github.com/miurahr/aqtinstall), which runs in a private Python
   environment under `.deps\tools` (Python comes from `winget` if it is missing).
3. The git submodules, the pinned gRPC toolchain, and a Debug build with the tests.

Each step is skipped when its result is already there, so re-running it is safe. Useful
options: `-Release` (set up and build Release), `-WithWhisper` (also build whisper.cpp for
speech-to-text), `-QtDir D:\Qt` (install Qt elsewhere; the script then sets `QT_ROOT_DIR` so
the build scripts find it), `-SkipBuild`, and `-CheckOnly` to report what is installed without
changing anything. Without `winget` (the *App Installer* package from the Microsoft Store),
install the requirements below by hand.

### Manual setup

Requirements:

- **Visual Studio 2022 or newer** (Community or Build Tools) with the *Desktop development
  with C++* workload. The scripts load the MSVC environment themselves, so a plain PowerShell
  prompt works, and the CMake and Ninja bundled with Visual Studio are used.
- **Qt 6 for MSVC 64-bit** with the *Qt Positioning*, *Qt WebChannel*, *Qt WebEngine*,
  *Qt gRPC* and *Qt Multimedia* modules. CI uses Qt 6.10.3 on Windows. Install it with the Qt
  online installer, or with [aqtinstall](https://github.com/miurahr/aqtinstall):

  ```powershell
  pip install aqtinstall
  aqt install-qt windows desktop 6.10.3 win64_msvc2022_64 -O C:\Qt `
    -m qtpositioning qtwebchannel qtwebengine qtgrpc qtmultimedia
  ```

- **Git for Windows**, with the submodules fetched as described under [Requirements](#requirements).

Build, run the tests, and launch:

```powershell
.\scripts\build.ps1 -NoRun        # Debug build + tests, don't launch
.\scripts\build.ps1               # same, then launch the app
.\scripts\build.ps1 -Release      # Release build
.\scripts\build.ps1 -Prefix C:\Qt\6.10.3\msvc2022_64   # if Qt isn't under C:\Qt
```

Qt is found from `-Prefix`, then `CMAKE_PREFIX_PATH`, then `QT_ROOT_DIR`, then the newest
`C:\Qt\6.x.y\msvc*_64` kit; a kit with every module listed above wins over a newer one
without them. If PowerShell refuses to run the scripts, allow local scripts once
with `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`, or run one with
`powershell -ExecutionPolicy Bypass -File .\scripts\build.ps1`.

The first build compiles the pinned gRPC toolchain (`setup-grpc.ps1`), which takes a while.
MSVC can't link libraries built for the debug C++ runtime with ones built for the release
runtime, so gRPC (and whisper.cpp, if you use it) is installed once per runtime flavour:
`.deps\grpc` for Release/RelWithDebInfo builds and `.deps\grpc-debug` for Debug builds. CMake
picks the matching one automatically, also when a build directory is reconfigured for another
build type. For the same reason, configuring by hand needs a single-config generator such as
Ninja (`-G Ninja -DCMAKE_BUILD_TYPE=...`); the Visual Studio generator isn't supported.

## Run on Windows

```powershell
.\scripts\build.ps1               # builds, then launches the app with Qt's DLLs on PATH
```

To run `build\debug\e2c.exe` directly, put the Qt kit's `bin` directory on `PATH` first. To
produce a self-contained app (Qt, Qt WebEngine and the MSVC runtime bundled next to `e2c.exe`)
that runs on machines without Qt or Visual Studio:

```powershell
.\scripts\release.ps1             # creates dist\e2c-<version>-windows-x64.zip
```

Serial assets under **UI-managed platform servers** aren't supported on Windows yet: Docker
Desktop can't pass serial ports into containers. UDP assets and **Connect to existing server**
work.

## Scripts

Use the helper scripts for the common workflows:

```bash
./scripts/setup-grpc.sh
./scripts/build.sh
./scripts/build.sh --release
./scripts/build.sh --no-run
./scripts/build.sh --no-tests
./scripts/release.sh
```

If Qt is installed in a non-standard location:

```bash
./scripts/build.sh --prefix /path/to/qt
./scripts/release.sh --prefix /path/to/qt
```

If you keep gRPC in a different repo-local path:

```bash
./scripts/build.sh --grpc-root /path/to/local/grpc --no-run
./scripts/release.sh --grpc-root /path/to/local/grpc
```

The release script creates a `.tar.gz` archive in `dist/`. On macOS, it will also run `macdeployqt` automatically if that tool is available.
The build script runs the test suite after a successful build by default, and
launches the app after that unless you pass `--no-run`. Use `--no-tests` only
when you intentionally want to skip test execution. Both the build and release
scripts bootstrap the repo-local gRPC toolchain automatically unless you pass
`--skip-grpc-setup`.

## Voice Commands

The GCS includes a push-to-talk voice command module: hold **F9** (or the top-bar
mic button), speak a command ("arm falcon one and take off to twenty meters"),
and release. Speech is transcribed locally by [whisper.cpp](https://github.com/ggml-org/whisper.cpp);
the transcript is turned into vehicle commands by a local LLM served by
[Ollama](https://ollama.com) using native tool calling. Safety-critical commands
(arm, disarm, takeoff, land, goto, return-home, mission start) always show an
on-screen confirmation card before anything is sent to the vehicle; unattended
confirmations auto-reject after 30 seconds. The Voice Assistant dock also accepts
typed commands, so the pipeline works without a microphone.

Setup:

```bash
./scripts/setup-whisper.sh --model large-v3-turbo-q5_0   # build whisper.cpp + download the default model
ollama pull qwen2.5:7b-instruct              # on the machine that will serve the LLM
ollama serve
```

whisper.cpp builds with Metal acceleration on macOS; on Linux and Windows it
uses CUDA when the toolkit is detected, otherwise CPU/OpenMP. On Windows, use
`.\scripts\setup-whisper.ps1 -BuildType Debug` for the default Debug app build
(drop `-BuildType` for `-Release` builds), and add `-Model <name>` to download a
model. The default `large-v3-turbo-q5_0` model gives the best accuracy; on
CPU-only machines a smaller model such as `base.en` is much faster (`./scripts/setup-whisper.sh --model base.en`, then pick
it in the voice settings dialog — the dropdown lists every downloaded model). If
whisper.cpp has not been built, the app still compiles and runs — speech-to-text
is disabled and typed commands keep working.

The gear icon in the Voice Assistant panel configures the Ollama URL/model (use a
remote URL to host the LLM on a beefier box), the push-to-talk key, the
microphone, and the whisper model. Settings persist via QSettings under
`voice/*` keys.

## Swarm control

E2C includes a centralized, GCS-side Boids controller for homogeneous groups of at least three UAVs
or USVs. It supports map-selected centroid destinations, automatic UAV preparation, rolling
formation guidance, group lifecycle commands, RTL monitoring, and Hold-on-fault behavior. See
[the swarm implementation guide](docs/swarm.md) for the complete current behavior, safety checks,
defaults, tests, and known limitations.

## Linting

Format all tracked C/C++ files with:

```bash
./scripts/lint.sh --all
```

Format only staged C/C++ files with:

```bash
./scripts/lint.sh --staged
```

The repository hook at `.githooks/pre-commit` runs full-project formatting
checks before commits, followed by `./scripts/build.sh --no-run`, so a commit
is blocked if the project does not build successfully or if any tests fail.

GitHub Actions also runs the same repository checks on pushes to `dev`,
`main`, and `master`, and on pull requests. The workflow lives at
`.github/workflows/build-checks.yml` and verifies formatting, installs gRPC and
protobuf packages on the Ubuntu runner, and then verifies build success plus
passing tests. A second job builds, tests and packages the Release
configuration on a Windows runner with MSVC. Like the Ubuntu job, it uses a
prebuilt gRPC (from conda-forge, through `build.ps1 -GrpcRoot`) rather than
compiling the pinned toolchain, which takes over two hours on a hosted runner.

On Windows, Git for Windows runs the pre-commit hook in Git Bash. The hook runs
`lint.sh` there (install the pinned formatter with
`pip install clang-format==21.1.6`), then builds with `build.ps1`.

## Directory Guide

The top-level module folders are intentionally kept in the repo with their own
`README.md` files so the project boundaries stay visible from day one.

Below that level, only create a new directory when you are adding a real file
to it. Do not pre-create deep feature folders.

Recommended structure as the project grows:

```text
src/
├── app/
│   └── main.cpp
├── application/
│   ├── mission_planning/
│   ├── telemetry/
│   └── fleet/
├── domain/
│   ├── vehicle/
│   ├── mission/
│   ├── telemetry/
│   └── geofence/
├── infrastructure/
│   ├── mavlink/
│   ├── video/
│   ├── maps/
│   └── persistence/
├── resources/
│   ├── icons/
│   └── styles/
└── ui/
    ├── main_window/
    ├── panels/
    ├── dialogs/
    ├── widgets/
    └── theme/

tests/
├── unit/
├── integration/
└── ui/
```

### `src/app/`

Use this for application startup only.

Put here:

- `main.cpp`
- app-wide Qt initialization
- dependency wiring
- top-level service construction

Do not put here:

- mission logic
- telemetry parsing
- widget implementation details

Keep `app/` thin. If a file starts gaining product logic, move that logic into
`application/`, `domain/`, or `infrastructure/`.

### `src/application/`

Use this for use cases and orchestration.

This layer coordinates workflows such as:

- building a mission from UI input
- starting or stopping vehicle actions
- preparing screen-ready state
- coordinating multiple services

Good fit:

- `MissionPlannerService`
- `TelemetryCoordinator`
- `FleetSessionController`

Bad fit:

- raw MAVLink packet handling
- Qt widget code
- low-level data storage code

This layer may depend on `domain/` and call into `infrastructure/` through
interfaces or adapters.

### `src/domain/`

Use this for the actual business concepts of the GCS.

Put here:

- entities
- value objects
- validation rules
- pure calculations
- mission, vehicle, telemetry, and geofence models

Good properties of domain code:

- small surface area
- easy to unit test
- minimal framework coupling

Avoid putting Qt UI classes or protocol SDK code here.

### `src/infrastructure/`

Use this for external integration boundaries.

Put here:

- MAVLink transport and protocol adapters
- video stream backends
- map providers
- file and settings persistence
- logging sinks

This is the layer most likely to depend on SDKs, network protocols, file
systems, and third-party libraries.

### `src/resources/`

Use this for shipped assets, not logic.

Put here:

- icons
- QSS or style assets
- fonts
- translations
- bundled sample files

Avoid mixing assets into the same folders as C++ sources once the project
starts growing.

### `src/ui/`

Use this for everything that renders or handles user interaction.

Suggested split:

- `main_window/` for the application shell
- `panels/` for large screen sections or dockable areas
- `dialogs/` for modal or transient flows
- `widgets/` for small reusable controls
- `theme/` for styling helpers, palette setup, and look-and-feel code

The UI layer can depend on `application/` and `domain/`, but it should not own
protocol handling or persistence details directly.

### `tests/`

Add tests next to the type of behavior being validated:

- `tests/unit/` for domain and application logic
- `tests/integration/` for infrastructure and boundary behavior
- `tests/ui/` for Qt widget and interaction coverage

Start with unit tests first. They will give you the most stability while the UI
and integrations are still moving.

## Dependency Rules

Use these rules to keep the project maintainable:

- `app/` may depend on everything because it is the composition root.
- `ui/` may depend on `application/` and `domain/`.
- `application/` may depend on `domain/` and abstractions implemented by
  `infrastructure/`.
- `infrastructure/` may depend on `domain/` and application-facing contracts.
- `domain/` should depend on as little as possible.

If you ever feel tempted to put MAVLink parsing into a widget, or to put UI
state formatting into the domain layer, stop and move that code outward or
inward appropriately.

## When To Create A New Directory

Create a new directory below the top-level modules only when one of these is
true:

- you are adding the first real implementation file for a new feature area
- a folder already has too many unrelated files
- a module has a clear ownership boundary
- tests for a subsystem need their own home

Do not create directories just because you might need them later.

## Install

```bash
cmake --install build
```
