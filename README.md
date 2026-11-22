<div align="center">

# E2C

**A desktop ground control station for UAVs and USVs.**

[![Build Checks](https://github.com/ProjectRohini/E2C-app/actions/workflows/build-checks.yml/badge.svg?branch=main)](https://github.com/ProjectRohini/E2C-app/actions/workflows/build-checks.yml)
![C++17](https://img.shields.io/badge/C%2B%2B-17-00599C?logo=cplusplus&logoColor=white)
![Qt 6](https://img.shields.io/badge/Qt-6.10%2B-41CD52?logo=qt&logoColor=white)
![Platforms](https://img.shields.io/badge/platforms-Linux%20%7C%20macOS%20%7C%20Windows-lightgrey)

[Quick start](#quick-start) · [Build guide](docs/building.md) · [Contributing](CONTRIBUTING.md) · [Releases](https://github.com/ProjectRohini/E2C-app/releases)

</div>

E2C connects to unmanned vehicles over gRPC and gives an operator one window for the map,
telemetry, video, missions, swarms and voice commands.

## Features

| Feature | What it does |
|---|---|
| 🗺️ **Live map** | Vehicle positions, headings and home markers. Pick a point to send a vehicle there. |
| 🧭 **Missions** | Plan waypoint missions on the map, validate them and upload them. |
| 📡 **Telemetry and control** | A telemetry panel for each vehicle, and controls that match its type. |
| 🎥 **Video** | A live feed card for each vehicle. |
| 🐳 **Platform servers** | Start the ArduPilot or PX4 SDK in Docker from the app, or connect to a running server. [More](docs/platform-servers.md) |
| 🐝 **Swarms** | Boids control for groups of three or more UAVs or USVs. [More](docs/swarm.md) |
| 🎙️ **Voice** | Push-to-talk commands, transcribed and understood on your machine. [More](docs/voice-commands.md) |

## Quick start

You need Qt 6.10 or newer (with the WebEngine, Positioning, gRPC and Multimedia modules),
CMake 3.21+ and a C++17 compiler.

```bash
git clone --recurse-submodules https://github.com/ProjectRohini/E2C-app.git
cd E2C-app
./scripts/build.sh    # build, run the tests, launch the app
```

<details>
<summary><b>Linux</b> (Ubuntu 26.04)</summary>

```bash
sudo apt install -y build-essential cmake git autoconf libtool pkg-config \
  qt6-base-dev qt6-webengine-dev qt6-webchannel-dev qt6-positioning-dev \
  qt6-grpc-dev qt6-multimedia-dev
./scripts/build.sh
```

</details>

<details>
<summary><b>macOS</b></summary>

```bash
brew install qt cmake
./scripts/build.sh --prefix "$(brew --prefix qt)"
```

</details>

<details>
<summary><b>Windows</b></summary>

From PowerShell, this installs Visual Studio Build Tools, Qt and everything else that is missing,
then builds:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
.\scripts\build.ps1
```

</details>

The first build compiles a pinned gRPC toolchain into `.deps/`, which takes a while. Later builds
reuse it. See the [build guide](docs/building.md) for options, other distros, and packaging.

## Documentation

| Guide | Covers |
|---|---|
| [Building](docs/building.md) | Requirements, each platform, build options, the gRPC toolchain, packaging |
| [Contributing](CONTRIBUTING.md) | Branches and releases, the commit hook, formatting, tests, CI, code layout |
| [Platform servers](docs/platform-servers.md) | Running vehicle SDKs in Docker from the app |
| [Voice commands](docs/voice-commands.md) | Setting up whisper.cpp and Ollama |
| [Swarm control](docs/swarm.md) | How the Boids controller works, its safety checks and limits |
