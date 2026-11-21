# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## What this is

E2C is a Qt 6 / C++17 desktop **Ground Control Station (GCS)** for controlling unmanned vehicles (UAVs and USVs) over gRPC. The UI is Qt Widgets; the app talks to vehicles via generated protobuf/gRPC clients. Built with CMake (3.21+).

## Commits and pull requests

Never mention AI, Claude, Anthropic, or any model in commit messages or PR titles/descriptions: no `Co-Authored-By` trailers, no "Generated with ..." footers, no AI attribution of any kind.

## First-time setup

```bash
git submodule update --init --recursive   # proto schemas live in the `proto/` submodule
./scripts/setup-grpc.sh                    # bootstrap repo-local gRPC + protobuf toolchain
```

The gRPC/protobuf toolchain installs to `.deps/grpc` (source in `.deps/src/grpc`, pinned to tag `v1.76.0`) with every dependency (protobuf, abseil, re2, c-ares, BoringSSL, zlib) built from gRPC's submodules as **static** libs, so the app links no system/Homebrew dylibs from that stack and survives package upgrades. `build.sh` bootstraps it automatically when missing (skipped with `--no-grpc-setup` or when `CI` is set). `e2c_configure_grpc()` runs in the top-level `CMakeLists.txt` **before** `find_package(Qt6)` so Qt's `WrapProtoc` lookup resolves to the same protobuf; it resolves the whole stack from `.deps/grpc` only (`NO_DEFAULT_PATH`, clearing cached `*_DIR`s pointing elsewhere), and **falls back to system-installed gRPC/protobuf** (with a warning) if `.deps/grpc` is absent — that is what CI does. `build.sh`/`release.sh` drop a CMake cache referencing paths that no longer exist (`e2c_reset_stale_cmake_cache` in `scripts/lib/common.sh`). Re-bootstrap with `./scripts/setup-grpc.sh --clean`; remove with `--remove`.

If the proto submodule is missing, the CMake configure step fails with a `FATAL_ERROR` telling you to run the submodule update.

## Common commands

```bash
./scripts/build.sh --no-run            # configure + build + run tests (Debug), don't launch app
./scripts/build.sh                     # same, then launch the app
./scripts/build.sh --release           # Release build
./scripts/build.sh --no-tests          # skip the test run
./scripts/build.sh --prefix /opt/homebrew/opt/qt   # if Qt isn't on the default CMake path

ctest --test-dir build/debug --output-on-failure        # run all tests
ctest --test-dir build/debug -R TelemetryUtilsTests -V  # run ONE test target

./scripts/lint.sh --all       # clang-format all tracked C/C++ files
./scripts/lint.sh --staged    # format + restage staged files (default)
./scripts/release.sh          # build a dist/*.tar.gz (runs macdeployqt on macOS)
```

Run the built app directly: macOS `./build/debug/e2c.app/Contents/MacOS/e2c`, Linux `./build/debug/e2c`.

**Windows** (MSVC + Ninja; PowerShell twins of the bash scripts, which load the Visual Studio environment themselves):

```powershell
.\scripts\setup-windows.ps1       # one-time machine setup: VS Build Tools, Qt (aqtinstall), submodules, gRPC, build; -CheckOnly reports only
.\scripts\build.ps1 -NoRun        # Debug build + tests; also -Release, -RelWithDebInfo, -NoTests, -Prefix <qt-kit>
.\scripts\setup-grpc.ps1 -BuildType Debug   # pinned gRPC, one install per MSVC runtime flavour
.\scripts\release.ps1             # dist\e2c-<version>-windows-x64.zip via windeployqt
```

MSVC can't mix debug- and release-runtime C++ libraries, so on Windows gRPC/whisper install to `.deps/grpc` + `.deps/grpc-debug` (and `.deps/whisper` + `.deps/whisper-debug`). `cmake/E2CGrpc.cmake` and `cmake/E2CWhisper.cmake` pick the `-debug` tree for MSVC Debug builds. Keep the `.ps1` files ASCII-only and Windows PowerShell 5.1 compatible.

Build uses `qt-cmake` if available, else `cmake`. Build dir defaults to `build/<buildtype>`. `compile_commands.json` is symlinked to the repo root after a build for editor tooling.

The pre-commit hook (`.githooks/pre-commit`) runs `lint.sh --staged` then `build.sh --no-run` (`build.ps1 -NoRun` on Windows), so a commit is blocked if formatting, build, or tests fail. CI (`.github/workflows/build-checks.yml`) runs the same checks. clang-format config: LLVM base, 2-space indent, 100-column limit, `SortIncludes: Never`.

## Layered architecture

Source is organized as strict dependency layers under `src/` (see `README.md` for the full rationale). Namespaces mirror the directory: `e2c::<layer>::<area>` (e.g. `e2c::ui::panels`, `e2c::infrastructure::vehicle`).

- **`app/`** — composition root only (`main.cpp`). Wires things together; no product logic.
- **`domain/`** — pure business types (`GeoPoint`, `MissionItem`, `AssetTypes`). Minimal framework coupling, no Qt UI or SDK code.
- **`application/`** — use-case contracts and orchestration. Holds the abstract `VehicleCommandApi` interface that the UI depends on.
- **`infrastructure/`** — external boundaries: the gRPC vehicle client, telemetry decoding/utilities.
- **`ui/`** — Qt Widgets. Subfolders: `main_window/` (the `MainWindow` shell), `panels/` (large dockable sections), `dialogs/`, `widgets/`, `shell/` (top bar, status strip), `models/`, `helpers/`, `theme/` (`UiTokens.h`), `icons/`.

Dependency rule: `app` → everything; `ui` → `application` + `domain`; `application` → `domain` + infra-implemented abstractions; `infrastructure` → `domain`; `domain` → as little as possible. Don't put protocol parsing in a widget or UI formatting in the domain.

Most sources compile into a single `e2c_ui` static library; the `e2c` executable is just `app/main.cpp` linked against it. When you add a `.cpp`/`.h`, register it in `src/CMakeLists.txt` (`E2C_LIBRARY_SOURCES` / `E2C_LIBRARY_HEADERS`).

## The vehicle command / gRPC stack (the non-obvious part)

`application::vehicle::VehicleCommandApi` is the abstract interface the UI codes against (sync `arm()`/`takeoff()`/... plus `*Async` variants taking a `QObject* context` + callback, and `latestTelemetry()`). `MainWindow` owns one `VehicleCommandApi` per connected asset.

`infrastructure::vehicle::QGrpcVehicleCommandApi` is the only implementation, and it runs **two different gRPC stacks** selected at runtime via an internal `Backend` enum (`None`/`Qt`/`Native`):

- **Qt gRPC backend** — uses Qt's `qt_add_protobuf` / `qt_add_grpc` generated client (`e2c_drone_proto`). UAV only.
- **Native gRPC backend** — uses standard `protoc` + `grpc_cpp_plugin` generated clients (`e2c_native_drone_proto` for UAV, `e2c_native_usv_proto` for USV), called over a raw `grpc++` channel. USV is native-only.

`src/CMakeLists.txt` generates all of these by **staging and rewriting** the submodule `.proto` files at configure time:
- For the Qt stack, `import` paths are flattened (`platforms/uav/common/types.proto` → `types.proto`).
- For the native stacks, the package is rewritten `e2c.gcs.asset.<uav|usv>.common` → `e2c.nativegrpc.asset.<...>.common` so the two stacks' C++ symbols don't collide. The native service paths in the `.cpp` therefore use `/e2c.nativegrpc.asset.uav.common.UavService/...`.

If you change proto handling, expect to touch the staging/rewrite blocks in `src/CMakeLists.txt`; those `string(REPLACE ...)` calls hard-`FATAL_ERROR` if the expected text isn't found, so a schema rename in the submodule can break configure.

`connectAsync` is intentionally **not** part of `VehicleCommandApi` — it's a `QGrpcVehicleCommandApi`-only entry point; only call it through the concrete type.

Telemetry decoding lives in `infrastructure/vehicle/RawTelemetryDecoder` and `TelemetryUtils`; results surface as `application::vehicle::TelemetrySnapshot` (all fields `std::optional`).

## Tests

Qt Test–based. Each file in `tests/CMakeLists.txt` (`E2C_TEST_SOURCES`) becomes its own executable + `ctest` test, linked against `e2c_ui` and `Qt6::Test`. Tests run with `QT_QPA_PLATFORM=offscreen`. Split: `tests/unit/` (domain + decoding logic), `tests/ui/` (widget/shell checks). Add a new test by dropping a `.cpp` into the right folder and listing it in `E2C_TEST_SOURCES`.
