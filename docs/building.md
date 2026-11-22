# Building E2C

## Requirements

| | Linux | macOS | Windows |
|---|---|---|---|
| Compiler | GCC or Clang with C++17 | Xcode Command Line Tools | Visual Studio 2022+ (*Desktop development with C++*) |
| Qt | 6.10 or newer | 6.10 or newer | 6.10 or newer, MSVC 64-bit |
| Tools | CMake 3.21+, Git | CMake 3.21+, Git | Git for Windows (CMake and Ninja come with Visual Studio) |

Qt needs the Widgets, WebEngine, WebChannel, Positioning, Protobuf, gRPC and Multimedia modules.
CI builds with Qt 6.11 on Linux and Qt 6.10 on Windows.

You don't need to install gRPC or protobuf; see [gRPC toolchain](#grpc-toolchain).

Clone with submodules. `proto/` holds the gRPC schemas, and `orchestrator/` holds the vehicle
SDKs for [platform servers](platform-servers.md):

```bash
git clone --recurse-submodules https://github.com/ProjectRohini/E2C-app.git
```

In an existing clone, run `git submodule update --init --recursive`. Configure fails with an
error if `proto/` is missing.

## Linux

On Ubuntu 26.04, the distro's Qt is new enough:

```bash
sudo apt install -y build-essential cmake git autoconf libtool pkg-config \
  qt6-base-dev qt6-webengine-dev qt6-webchannel-dev qt6-positioning-dev \
  qt6-grpc-dev qt6-multimedia-dev
./scripts/build.sh --no-run
./build/debug/e2c
```

On older distros, install Qt with the [Qt online installer](https://www.qt.io/download-qt-installer)
or [aqtinstall](https://github.com/miurahr/aqtinstall), and pass the kit with `--prefix`:

```bash
./scripts/build.sh --prefix ~/Qt/6.11.1/gcc_64
```

## macOS

```bash
brew install qt cmake
./scripts/build.sh --prefix "$(brew --prefix qt)" --no-run
./build/debug/e2c.app/Contents/MacOS/e2c
```

## Windows

Windows builds use MSVC and Ninja through PowerShell scripts that mirror the bash ones. They work
in Windows PowerShell 5.1 and PowerShell 7.

### Setup script

On a fresh machine, run this once from a normal PowerShell prompt:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
```

It installs anything missing, then builds and runs the tests:

1. Git for Windows and Visual Studio 2022 Build Tools, through `winget`. Installers that need
   administrator rights show a UAC prompt.
2. Qt 6.10.3 for MSVC with the required modules, into `C:\Qt`, through aqtinstall in a private
   Python environment under `.deps\tools`.
3. The submodules, the pinned gRPC toolchain, and a Debug build.

Finished steps are skipped, so running it again is safe.

| Option | Effect |
|---|---|
| `-Release` | Set up and build Release |
| `-WithWhisper` | Also build whisper.cpp for [voice commands](voice-commands.md) |
| `-QtDir D:\Qt` | Install Qt somewhere else |
| `-SkipBuild` | Install requirements only |
| `-CheckOnly` | Report what is installed without changing anything |

### Manual setup

Install Visual Studio 2022+ with *Desktop development with C++*, Git for Windows, and Qt:

```powershell
pip install aqtinstall
aqt install-qt windows desktop 6.10.3 win64_msvc2022_64 -O C:\Qt `
  -m qtpositioning qtwebchannel qtwebengine qtgrpc qtmultimedia
```

Then build:

```powershell
.\scripts\build.ps1 -NoRun        # Debug build and tests
.\scripts\build.ps1               # same, then launch the app
.\scripts\build.ps1 -Release
.\scripts\build.ps1 -Prefix C:\Qt\6.10.3\msvc2022_64
```

### Notes

- The scripts load the MSVC environment themselves, so a plain PowerShell prompt works.
- Qt is found from `-Prefix`, then `CMAKE_PREFIX_PATH`, then `QT_ROOT_DIR`, then the newest
  `C:\Qt\6.x.y\msvc*_64` kit. A kit with every required module wins over a newer one without
  them.
- If PowerShell refuses to run scripts, run `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned`
  once.
- MSVC can't mix libraries built for the debug and release C++ runtimes, so gRPC and whisper.cpp
  are installed once per runtime: `.deps\grpc` for Release and `.deps\grpc-debug` for Debug.
  CMake picks the right one.
- When configuring by hand, use a single-config generator such as Ninja
  (`-G Ninja -DCMAKE_BUILD_TYPE=...`). The Visual Studio generator isn't supported.
- To run `build\debug\e2c.exe` directly, put the Qt kit's `bin` folder on `PATH` first.
  `build.ps1` does this when it launches the app.

## Build options

`./scripts/build.sh` configures, builds, runs the tests, and launches the app. `build.ps1` takes
the same options in PowerShell form (`-NoRun`, `-Release`, ...).

| Option | Effect |
|---|---|
| `--debug` / `--release` | Build type (default: Debug) |
| `--no-run` | Don't launch the app |
| `--no-tests` | Skip the tests |
| `--prefix <path>` | Qt kit to build against |
| `--build-dir <path>` | Build folder (default: `build/<build type>`) |
| `--jobs <count>` | Parallel build jobs |
| `--no-grpc-setup` | Don't build the pinned gRPC toolchain when it's missing |

Each build links `compile_commands.json` into the repository root for clangd and other editors.

## gRPC toolchain

E2C builds against gRPC `v1.76.0`, installed inside the repository at `.deps/grpc`. It's built
with its own protobuf, abseil, re2, c-ares, BoringSSL and zlib, all as static libraries. Nothing
from that stack is linked from the system, so Homebrew or distro upgrades can't break a build.

`build.sh` builds it the first time; that takes a while. To manage it yourself:

```bash
./scripts/setup-grpc.sh            # build or refresh
./scripts/setup-grpc.sh --clean    # rebuild from scratch
./scripts/setup-grpc.sh --remove   # delete it
```

Without `.deps/grpc`, CMake uses a system-installed gRPC and protobuf and prints a warning; CI
relies on this. The build scripts also throw away a CMake cache that points at paths that no
longer exist, such as a removed macOS SDK or Homebrew keg, and configure again.

## Packaging

```bash
./scripts/release.sh      # dist/e2c-<version>-<platform>.tar.gz
.\scripts\release.ps1     # dist\e2c-<version>-windows-x64.zip
```

Both build Release first. The version comes from `project(... VERSION ...)` in `CMakeLists.txt`.

- On macOS, `release.sh` bundles Qt into the app with `macdeployqt` when it's installed.
- On Windows, the zip includes Qt, Qt WebEngine and the MSVC runtime, so it runs on machines
  without them.
- `release.sh` takes `--prefix`, `--build-dir`, `--dist-dir`, `--jobs` and `--clean`.
