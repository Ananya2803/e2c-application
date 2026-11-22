# Contributing to E2C

Start with the [build guide](docs/building.md) to get a working build.

## Branches and releases

- `main` holds released code, and `dev` is where work is integrated.
- Branch off `dev` with a name like `feat/...` or `fix/...`, then open a pull request into
  `dev`. Merge once CI passes. Merged branches are deleted automatically.
- **Release:** open a pull request from `dev` into `main` that bumps `VERSION` in
  `CMakeLists.txt`. After it merges, tag the merge commit `vX.Y.Z` and publish a GitHub release.
- **Hotfix:** branch off `main`, merge back into `main`, tag a patch release, then merge `main`
  into `dev`.

## Commit hook

Turn it on once per clone:

```bash
git config core.hooksPath .githooks
```

Before each commit, it formats staged files, then builds and runs the tests. Any failure blocks
the commit. On Windows, it runs in Git Bash and builds with `build.ps1`.

## Formatting

The code uses clang-format 21.1.6: LLVM style, 2-space indent, 100 columns. Install that exact
version so your output matches CI:

```bash
pip install clang-format==21.1.6
./scripts/lint.sh --staged    # format staged files and restage them
./scripts/lint.sh --all       # format every tracked C/C++ file
```

## Tests

Tests use Qt Test and run headless. Each file in `tests/unit/` or `tests/ui/` becomes its own
CTest test. To add one, put the `.cpp` in the right folder and list it in `E2C_TEST_SOURCES` in
`tests/CMakeLists.txt`.

```bash
ctest --test-dir build/debug --output-on-failure          # all tests
ctest --test-dir build/debug -R TelemetryUtilsTests -V    # one test
```

## CI

[`build-checks.yml`](.github/workflows/build-checks.yml) runs on every pull request and on pushes
to `dev` and `main`:

- **Ubuntu:** checks formatting, then builds and runs the tests.
- **macOS:** builds and runs the tests, catching Qt behaviour that differs from Linux.
- **Windows:** builds, tests and packages a Release build with MSVC.

All jobs use prebuilt gRPC, because compiling the pinned toolchain takes hours on a hosted
runner.

## Code layout

```text
src/
├── app/              composition root: main.cpp and wiring only
├── domain/           business types: assets, missions, navigation, swarm
├── application/      use-case contracts and orchestration
├── infrastructure/   gRPC vehicle client, Docker runtime, whisper
├── ui/               Qt Widgets: main window, panels, dialogs, widgets, theme
└── resources/        icons and other shipped assets
tests/                unit/ and ui/ tests, shared helpers/
proto/                gRPC schemas (submodule)
orchestrator/         vehicle SDKs for platform servers (submodule)
scripts/              build, setup, lint and release scripts
```

Namespaces follow the folders, for example `e2c::ui::panels`. Most code builds into the `e2c_ui`
static library, which `app/main.cpp` links into the `e2c` executable. Register new files in
`E2C_LIBRARY_SOURCES` or `E2C_LIBRARY_HEADERS` in `src/CMakeLists.txt`.

Dependencies point inward:

- `app` may use everything.
- `ui` uses `application` and `domain`.
- `application` uses `domain` and interfaces that `infrastructure` implements.
- `infrastructure` uses `domain`.
- `domain` depends on as little as possible.

Protocol parsing doesn't belong in a widget, and UI formatting doesn't belong in the domain.
