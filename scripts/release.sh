#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
BUILD_DIR="${ROOT_DIR}/build/release"
DIST_DIR="${ROOT_DIR}/dist"
STAGE_ROOT="${DIST_DIR}/stage"
PREFIX_PATH="${CMAKE_PREFIX_PATH:-}"
GRPC_ROOT="${E2C_GRPC_ROOT:-$ROOT_DIR/.deps/grpc}"
JOBS=""
CLEAN_BUILD=0
SETUP_GRPC=1

# usage prints the help text describing supported CLI options for scripts/release.sh.
usage() {
  cat <<'EOF'
Usage: ./scripts/release.sh [options]

Options:
  --build-dir <path>   Override the release build directory
  --dist-dir <path>    Override the output directory for release artifacts
  --prefix <path>      Set CMAKE_PREFIX_PATH for Qt discovery
  --grpc-root <path>   Override the repo-local gRPC install prefix
  --jobs <count>       Build with a specific parallel job count
  --clean              Remove the release build directory before building
  --skip-grpc-setup    Reuse the configured local gRPC path without bootstrapping it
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

project_name() {
  sed -nE 's/^project\(([A-Za-z0-9_]+) VERSION .*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1
}

project_version() {
  sed -nE 's/^project\([A-Za-z0-9_]+ VERSION ([^ ]+) .*/\1/p' "$ROOT_DIR/CMakeLists.txt" | head -n 1
}

platform_tag() {
  local os arch
  os="$(uname -s | tr '[:upper:]' '[:lower:]')"
  arch="$(uname -m | tr '[:upper:]' '[:lower:]')"
  printf '%s-%s' "$os" "$arch"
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

while [[ $# -gt 0 ]]; do
  case "$1" in
  --build-dir)
    BUILD_DIR="$2"
    shift 2
    ;;
  --dist-dir)
    DIST_DIR="$2"
    STAGE_ROOT="${DIST_DIR}/stage"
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
  --clean)
    CLEAN_BUILD=1
    shift
    ;;
  --skip-grpc-setup)
    SETUP_GRPC=0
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

if [[ -z "$JOBS" ]]; then
  JOBS="$(detect_jobs)"
fi

GRPC_ROOT="$(normalize_path_from_root "$GRPC_ROOT")"

if [[ "$SETUP_GRPC" -eq 1 ]]; then
  "$ROOT_DIR/scripts/setup-grpc.sh" --install-dir "$GRPC_ROOT" --jobs "$JOBS"
fi

APP_NAME="$(project_name)"
APP_VERSION="$(project_version)"
PLATFORM="$(platform_tag)"
INSTALL_DIR="${STAGE_ROOT}/${APP_NAME}-${APP_VERSION}-${PLATFORM}"
ARCHIVE_PATH="${DIST_DIR}/${APP_NAME}-${APP_VERSION}-${PLATFORM}.tar.gz"

if [[ -z "$APP_NAME" || -z "$APP_VERSION" ]]; then
  echo "Unable to determine project name/version from CMakeLists.txt" >&2
  exit 1
fi

if [[ "$CLEAN_BUILD" -eq 1 ]]; then
  rm -rf "$BUILD_DIR"
fi

rm -rf "$INSTALL_DIR"
mkdir -p "$DIST_DIR" "$STAGE_ROOT"

CONFIGURE_CMD=(cmake)
if command -v qt-cmake >/dev/null 2>&1; then
  CONFIGURE_CMD=(qt-cmake)
fi

CONFIGURE_ARGS=(
  -S "$ROOT_DIR"
  -B "$BUILD_DIR"
  -DCMAKE_BUILD_TYPE=Release
  -DE2C_ENABLE_GRPC=ON
  -DE2C_GRPC_ROOT="$GRPC_ROOT"
)

if [[ -n "$PREFIX_PATH" ]]; then
  CONFIGURE_ARGS+=("-DCMAKE_PREFIX_PATH=$PREFIX_PATH")
fi

echo "Configuring Release build in $BUILD_DIR"
"${CONFIGURE_CMD[@]}" "${CONFIGURE_ARGS[@]}"

echo "Building release artifact with $JOBS job(s)"
cmake --build "$BUILD_DIR" --parallel "$JOBS"

echo "Installing into $INSTALL_DIR"
cmake --install "$BUILD_DIR" --prefix "$INSTALL_DIR"

if [[ "$(uname -s)" == "Darwin" ]] && command -v macdeployqt >/dev/null 2>&1; then
  APP_BUNDLE="${INSTALL_DIR}/${APP_NAME}.app"
  if [[ -d "$APP_BUNDLE" ]]; then
    echo "Bundling Qt frameworks with macdeployqt"
    macdeployqt "$APP_BUNDLE"
  fi
fi

rm -f "$ARCHIVE_PATH"
tar -C "$STAGE_ROOT" -czf "$ARCHIVE_PATH" "$(basename "$INSTALL_DIR")"

echo "Release archive created: $ARCHIVE_PATH"
