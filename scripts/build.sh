#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_TYPE="Debug"
BUILD_DIR=""
PREFIX_PATH="${CMAKE_PREFIX_PATH:-}"
GRPC_ROOT="${E2C_GRPC_ROOT:-$ROOT_DIR/.deps/grpc}"
JOBS=""
RUN_APP=1
RUN_TESTS=1
SETUP_GRPC=1

# usage prints the help message describing supported command-line options for ./scripts/build.sh.
usage() {
  cat <<'EOF'
Usage: ./scripts/build.sh [options]

Options:
  --debug              Configure a Debug build (default)
  --release            Configure a Release build
  --build-dir <path>   Override the build directory
  --prefix <path>      Set CMAKE_PREFIX_PATH for Qt discovery
  --grpc-root <path>   Override the repo-local gRPC install prefix
  --jobs <count>       Build with a specific parallel job count
  --skip-grpc-setup    Reuse the configured local gRPC path without bootstrapping it
  --no-tests           Build without running the test suite
  --no-run             Build without launching the app
  --help               Show this help text
EOF
}

detect_jobs() {
  if command -v nproc >/dev/null 2>&1; then
    nproc
    return
  fi

  if command -v sysctl >/dev/null 2>&1; then
    sysctl -n hw.ncpu
    return
  fi

  echo 4
}

normalize_path_from_root() {
  local raw_path="$1"
  local absolute_path=""

  if [[ -z "$raw_path" ]]; then
    printf '%s\n' ""
    return
  fi

  if [[ "$raw_path" == /* ]]; then
    absolute_path="$raw_path"
  else
    absolute_path="$ROOT_DIR/$raw_path"
  fi

  if command -v realpath >/dev/null 2>&1; then
    if realpath -m "$absolute_path" >/dev/null 2>&1; then
      realpath -m "$absolute_path"
      return
    fi
  fi

  local parent_dir
  parent_dir="$(dirname "$absolute_path")"

  if [[ -d "$parent_dir" ]]; then
    printf '%s/%s\n' "$(cd "$parent_dir" && pwd -P)" "$(basename "$absolute_path")"
    return
  fi

  printf '%s\n' "$absolute_path"
}

require_option_value() {
  local option_name="$1"
  local option_value="${2-}"

  if [[ -z "$option_value" || "$option_value" == -* ]]; then
    echo "Missing value for ${option_name}" >&2
    usage >&2
    exit 1
  fi
}

project_name() {
  sed -nE 's/^project\(([A-Za-z0-9_]+) VERSION .*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1
}

sync_compile_commands() {
  local compile_commands_path="$BUILD_DIR/compile_commands.json"

  if [[ -f "$compile_commands_path" ]]; then
    ln -sf "$compile_commands_path" "$ROOT_DIR/compile_commands.json"
  fi
}

resolve_app_path() {
  local app_name="$1"

  if [[ "$(uname -s)" == "Darwin" ]]; then
    if [[ -d "$BUILD_DIR/${app_name}.app" ]]; then
      printf '%s\n' "$BUILD_DIR/${app_name}.app"
      return
    fi

    find "$BUILD_DIR" -maxdepth 3 -type d -name "${app_name}.app" | head -n 1
    return
  fi

  if [[ -x "$BUILD_DIR/$app_name" ]]; then
    printf '%s\n' "$BUILD_DIR/$app_name"
    return
  fi

  find "$BUILD_DIR" -maxdepth 3 -type f -name "$app_name" | head -n 1
}

launch_app() {
  local app_name="$1"
  local app_path

  app_path="$(resolve_app_path "$app_name")"

  if [[ -z "$app_path" ]]; then
    echo "Unable to locate built app for $app_name in $BUILD_DIR" >&2
    return 1
  fi

  if [[ "$(uname -s)" == "Darwin" ]]; then
    echo "Launching $app_path"
    open "$app_path"
    return
  fi

  if [[ -z "${DISPLAY:-}" && -z "${WAYLAND_DISPLAY:-}" ]]; then
    echo "Skipping launch because no graphical display was detected"
    return
  fi

  echo "Launching $app_path"
  nohup "$app_path" >/dev/null 2>&1 &
}

while [[ $# -gt 0 ]]; do
  case "$1" in
  --debug)
    BUILD_TYPE="Debug"
    shift
    ;;
  --release)
    BUILD_TYPE="Release"
    shift
    ;;
  --build-dir)
    BUILD_DIR="$2"
    shift 2
    ;;
  --prefix)
    PREFIX_PATH="$2"
    shift 2
    ;;
  --grpc-root)
    require_option_value "$1" "${2-}"
    GRPC_ROOT="$2"
    shift 2
    ;;
  --jobs)
    JOBS="$2"
    shift 2
    ;;
  --skip-grpc-setup)
    SETUP_GRPC=0
    shift
    ;;
  --no-tests)
    RUN_TESTS=0
    shift
    ;;
  --no-run)
    RUN_APP=0
    shift
    ;;
  --help | -h)
    usage
    exit 0
    ;;
  *)
    echo "Unknown option: $1" >&2
    usage >&2
    exit 1
    ;;
  esac
done

if [[ -z "$BUILD_DIR" ]]; then
  BUILD_DIR="$ROOT_DIR/build/$(printf '%s' "$BUILD_TYPE" | tr '[:upper:]' '[:lower:]')"
fi

GRPC_ROOT="$(normalize_path_from_root "$GRPC_ROOT")"

if [[ -z "$JOBS" ]]; then
  JOBS="$(detect_jobs)"
fi

if [[ "$SETUP_GRPC" -eq 1 ]]; then
  "$ROOT_DIR/scripts/setup-grpc.sh" --install-dir "$GRPC_ROOT" --jobs "$JOBS"
fi

APP_NAME="$(project_name)"

if [[ -z "$APP_NAME" ]]; then
  echo "Unable to determine project name from CMakeLists.txt" >&2
  exit 1
fi

CONFIGURE_CMD=(cmake)
if command -v qt-cmake >/dev/null 2>&1; then
  CONFIGURE_CMD=(qt-cmake)
fi

CONFIGURE_ARGS=(
  -S "$ROOT_DIR"
  -B "$BUILD_DIR"
  -DCMAKE_BUILD_TYPE="$BUILD_TYPE"
  -DE2C_ENABLE_GRPC=ON
  -DE2C_GRPC_ROOT="$GRPC_ROOT"
)

if [[ -n "$PREFIX_PATH" ]]; then
  CONFIGURE_ARGS+=("-DCMAKE_PREFIX_PATH=$PREFIX_PATH")
fi

echo "Configuring $BUILD_TYPE build in $BUILD_DIR"
"${CONFIGURE_CMD[@]}" "${CONFIGURE_ARGS[@]}"

echo "Building with $JOBS job(s)"
cmake --build "$BUILD_DIR" --parallel "$JOBS"

if [[ "$RUN_TESTS" -eq 1 ]]; then
  echo "Running tests"
  ctest --test-dir "$BUILD_DIR" --output-on-failure
fi

sync_compile_commands

APP_PATH="$(resolve_app_path "$APP_NAME")"

if [[ -n "$APP_PATH" ]]; then
  echo "Build ready: $APP_PATH"
elif [[ "$(uname -s)" == "Darwin" ]]; then
  echo "Build ready: $BUILD_DIR/${APP_NAME}.app"
else
  echo "Build ready: $BUILD_DIR/$APP_NAME"
fi

if [[ "$RUN_APP" -eq 1 ]]; then
  launch_app "$APP_NAME"
fi
