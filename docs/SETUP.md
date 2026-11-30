# Setting up E2C from scratch (Windows)

This guide takes a clean Windows 10/11 PC to a running E2C ground control station, with a
simulated drone to fly. Build details for Linux and macOS are in [building.md](building.md).

Plan for about an hour the first time: most of it is the one-off gRPC build.

## 1. What you need

| | Notes |
|---|---|
| Windows 10/11, 64-bit | 16 GB RAM and 30 GB free disk recommended |
| Internet access | For the install, and at run time for the map tiles |
| GitHub access to `ProjectRohini` | The repository and both submodules are private |
| [Docker Desktop](https://www.docker.com/products/docker-desktop/) | Only to start vehicle servers from the app |
| WSL 2 with Ubuntu | Only for the ArduPilot simulator |

The setup script installs the rest: Git, Visual Studio 2022 Build Tools, Qt 6.10.3 and the
gRPC toolchain.

## 2. Get the code

Open **PowerShell** and run:

```powershell
cd D:\projects        # any folder; avoid paths with spaces
git clone --recurse-submodules https://github.com/ProjectRohini/E2C-app.git
cd E2C-app
git checkout feat/ui-enhance-latest
git submodule update --init --recursive
```

If Git isn't installed yet, install it first with `winget install --id Git.Git -e`, then open a
new PowerShell window.

If you already have a clone, update it instead:

```powershell
cd D:\projects\E2C-app
git fetch origin
git checkout feat/ui-enhance-latest
git pull
git submodule update --init --recursive
```

## 3. Install the requirements and build

Run once, from the repository folder:

```powershell
Set-ExecutionPolicy -Scope CurrentUser RemoteSigned    # once per user, if scripts are blocked
powershell -ExecutionPolicy Bypass -File .\scripts\setup-windows.ps1
```

This installs anything missing, then builds and runs the tests. Steps that are already done are
skipped, so it's safe to run again. It may show UAC prompts for the Visual Studio and Git
installers.

| Option | Effect |
|---|---|
| `-CheckOnly` | Only report what is installed |
| `-SkipBuild` | Install requirements, don't build |
| `-WithWhisper` | Also build whisper.cpp for voice commands |
| `-QtDir D:\Qt` | Install Qt somewhere other than `C:\Qt` |

## 4. Files that are not in Git

Copy these by hand from the existing machine. Both are git-ignored on purpose.

| File | Put it in | What it does | Without it |
|---|---|---|---|
| `cesium-ion.token` | Repository root | Cesium ion access token for the 3D map | 3D map is flat: no terrain or 3D buildings |
| `sensor-feeds\acoustic.mp4` | Repository root | Acoustic sensor feed for Sensor View | That tile shows **NO SIGNAL** |
| `sensor-feeds\radar.mp4`, `sensor-feeds\rf.mp4` | Repository root | Radar and RF feeds, when available | Those tiles show **NO SIGNAL** |

The app also looks for both next to `e2c.exe`, which is how a packaged copy finds them.

To make a new Cesium token, sign in at [ion.cesium.com](https://ion.cesium.com), open
**Access Tokens**, copy the default token, and save it as the only line of `cesium-ion.token`.
Never commit it.

The video workspace also needs `ffmpeg` on `PATH` for camera streams:

```powershell
winget install --id Gyan.FFmpeg -e
```

## 5. Build and run

The UI work is built into `build\ui-debug`:

```powershell
.\scripts\build.ps1 -BuildDir build\ui-debug -NoRun     # configure, build, run the tests
.\scripts\build.ps1 -BuildDir build\ui-debug -NoTests   # build and launch, skipping the tests
```

To launch an existing build directly, put Qt on `PATH` first:

```powershell
$env:Path = "C:\Qt\6.10.3\msvc2022_64\bin;$env:Path"
.\build\ui-debug\e2c.exe
```

To rebuild while the app is open, close it first, because Windows locks the running `.exe`:

```powershell
Stop-Process -Name e2c -ErrorAction SilentlyContinue
.\scripts\build.ps1 -BuildDir build\ui-debug -NoRun
```

Run a single test:

```powershell
ctest --test-dir build\ui-debug -R Map3DWidgetTests --output-on-failure
```

### Feature switches

The Sensor View tab and the 3D map can each be compiled out without changing code:

```powershell
cmake -S . -B build\ui-debug -DE2C_ENABLE_SENSOR_VIEW=OFF -DE2C_ENABLE_MAP_3D=OFF
cmake --build build\ui-debug
```

Set them back to `ON` to restore them.

## 6. Fly a simulated drone

You need two pieces, and both must be running:
- a simulated ArduCopter (SITL) in WSL
- the ArduPilot vehicle server, which the app starts in Docker

### 6.1 Install WSL and ArduPilot (once)

In an **administrator** PowerShell:

```powershell
wsl --install -d Ubuntu
```

Restart if asked, open **Ubuntu** from the Start menu and create a user. Then, in Ubuntu:

```bash
sudo apt update && sudo apt install -y git
git clone --recurse-submodules https://github.com/ArduPilot/ardupilot.git ~/ardupilot
cd ~/ardupilot
Tools/environment_install/install-prereqs-ubuntu.sh -y
. ~/.profile
./waf configure --board sitl
./waf copter
```

### 6.2 Start the simulator

In Ubuntu, start a copter over Delhi and send its MAVLink to Windows on UDP 14550:

```bash
WIN_HOST=$(ip route show default | awk '{print $3}')    # the Windows host as seen from WSL
cd ~/ardupilot/ArduCopter
../Tools/autotest/sim_vehicle.py -v ArduCopter \
  --custom-location=28.614,77.144,216,0 \
  --out "$WIN_HOST:14550"
```

If WSL uses mirrored networking (`networkingMode=mirrored` in `.wslconfig`), use
`--out 127.0.0.1:14550` instead.

`--custom-location` also sets the home point, so Return to Launch comes back to Delhi. Without
it, ArduPilot starts at its default site in Australia.

### 6.3 Connect from the app

1. Start **Docker Desktop** and wait until it reports that it is running.
2. Start E2C, open **Add Asset**, and choose the ArduPilot UAV platform with UDP port **14550**.
3. E2C builds and starts the vehicle server in Docker. The first time takes a few minutes.
4. The drone appears in the roster and on the map over Delhi. The link pill turns green.

If nothing arrives, allow UDP 14550 through Windows Defender Firewall for WSL, and check that the
simulator console shows a heartbeat.

## 7. Troubleshooting

| Symptom | Fix |
|---|---|
| "Qt6Core.dll was not found" when starting `e2c.exe` | Put `C:\Qt\6.10.3\msvc2022_64\bin` on `PATH` (section 5) |
| Build fails with "cannot open e2c.exe for writing" | The app is still running: `Stop-Process -Name e2c` |
| Configure fails about `proto/` | `git submodule update --init --recursive` |
| Submodule clone asks for a password or fails | Your GitHub account needs access to the ProjectRohini repositories |
| Add Asset can't start the vehicle server | Start Docker Desktop and wait until it is running |
| 3D map is flat, with no buildings | `cesium-ion.token` is missing or invalid (section 4) |
| 3D map says the map service could not be reached | No internet access; the 3D library and tiles load online |
| Sensor View tile shows NO SIGNAL | Its video is missing from `sensor-feeds\` (section 4) |
| Scripts are blocked | `Set-ExecutionPolicy -Scope CurrentUser RemoteSigned` |
| A rebuild behaves oddly after updating | Delete `build\ui-debug` and build again |
