# E2C

## Requirements

- Qt 6
- CMake 3.21+
- A C++17 compiler

## Build on macOS

```bash
qt-cmake -S . -B build
cmake --build build
```

## Run on macOS

```bash
./build/e2c.app/Contents/MacOS/e2c
```

If your Qt installation is not on the default CMake search path, configure with:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt
cmake --build build
```

## Build on Linux

Example for Ubuntu or Debian:

```bash
sudo apt update
sudo apt install -y build-essential cmake qt6-base-dev
cmake -S . -B build
cmake --build build
```

## Run on Linux

```bash
./build/e2c
```

If Qt 6 is installed in a custom location, configure with:

```bash
cmake -S . -B build -DCMAKE_PREFIX_PATH=/path/to/qt
cmake --build build
```

## Scripts

Use the helper scripts for the common workflows:

```bash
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

The release script creates a `.tar.gz` archive in `dist/`. On macOS, it will also run `macdeployqt` automatically if that tool is available.
The build script runs the test suite after a successful build by default, and
launches the app after that unless you pass `--no-run`. Use `--no-tests` only
when you intentionally want to skip test execution.

## Linting

Format all tracked C/C++ files with:

```bash
./scripts/lint.sh --all
```

Format only staged C/C++ files with:

```bash
./scripts/lint.sh --staged
```

The repository hook at `.githooks/pre-commit` is intended to run the staged
lint automatically before commits, followed by `./scripts/build.sh --no-run`
so a commit is blocked if the project does not build successfully or if any
tests fail.

GitHub Actions also runs the same repository checks on pushes to `dev`,
`main`, and `master`, and on pull requests. The workflow lives at
`.github/workflows/build-checks.yml` and verifies formatting, build success,
and passing tests on `ubuntu-latest` for fast CI feedback.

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
