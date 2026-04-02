#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
GRPC_VERSION="v1.76.0"
INSTALL_DIR="${ROOT_DIR}/.deps/grpc"
SOURCE_DIR="${ROOT_DIR}/.deps/src/grpc"
BUILD_DIR="${ROOT_DIR}/.deps/build/grpc"
JOBS=""
CLEAN=0
REMOVE_ONLY=0

# usage prints the help/usage text describing supported CLI options for the setup-grpc.sh script.
usage() {
  cat <<'EOF'
Usage: ./scripts/setup-grpc.sh [options]

Options:
  --version <tag>        gRPC git tag to install locally (default: v1.76.0)
  --install-dir <path>   Install prefix for the local gRPC toolchain
  --source-dir <path>    Clone destination for the gRPC source checkout
  --build-dir <path>     Build directory for the gRPC CMake build
  --jobs <count>         Build with a specific parallel job count
  --clean                Remove the local gRPC source/build/install before rebuilding
  --remove               Remove the local gRPC source/build/install and exit
  --help                 Show this help text
EOF
}

# detect_jobs prints a sensible default parallel job count (prefers `nproc`, then `sysctl -n hw.ncpu`, falls back to `4`).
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

canonicalize_existing_path() {
  local path_to_canonicalize="$1"

  if [[ -z "$path_to_canonicalize" || ! -e "$path_to_canonicalize" ]]; then
    return 1
  fi

  if command -v realpath >/dev/null 2>&1; then
    realpath "$path_to_canonicalize" 2>/dev/null && return 0
  fi

  if [[ -d "$path_to_canonicalize" ]]; then
    (cd "$path_to_canonicalize" && pwd -P)
    return
  fi

  local parent_dir
  parent_dir="$(dirname "$path_to_canonicalize")"
  printf '%s/%s\n' "$(cd "$parent_dir" && pwd -P)" "$(basename "$path_to_canonicalize")"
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

is_safe_removal_target() {
  local path_to_check="$1"
  local canonical_path=""

  if [[ -z "$path_to_check" || "$path_to_check" == "/" || "$path_to_check" == "." ]]; then
    return 1
  fi

  canonical_path="$(canonicalize_existing_path "$path_to_check")" || return 1
  if [[ -z "$canonical_path" || "$canonical_path" == "/" || "$canonical_path" == "." ]]; then
    return 1
  fi

  case "$canonical_path" in
  "$ROOT_DIR"/.deps/* | /tmp/* | /var/folders/*)
    return 0
    ;;
  *)
    return 1
    ;;
  esac
}

safe_remove_path() {
  local path_to_remove="$1"
  local label="$2"

  if [[ ! -e "$path_to_remove" ]]; then
    return 0
  fi

  if ! is_safe_removal_target "$path_to_remove"; then
    echo "Refusing to remove unsafe ${label} path: ${path_to_remove}" >&2
    return 1
  fi

  rm -rf -- "$path_to_remove"
}

remove_grpc_tree() {
  local removal_failed=0

  safe_remove_path "$INSTALL_DIR" "install" || removal_failed=1
  safe_remove_path "$SOURCE_DIR" "source" || removal_failed=1
  safe_remove_path "$BUILD_DIR" "build" || removal_failed=1

  return "$removal_failed"
}

# is_installed checks whether a local gRPC installation exists at INSTALL_DIR by verifying the gRPC CMake config file and that `protoc` and `grpc_cpp_plugin` are executable.
is_installed() {
  [[ -f "$INSTALL_DIR/lib/cmake/grpc/gRPCConfig.cmake" &&
     -x "$INSTALL_DIR/bin/protoc" &&
     -x "$INSTALL_DIR/bin/grpc_cpp_plugin" ]]
}

# has_matching_version checks whether INSTALL_DIR/.grpc-version exists and exactly matches GRPC_VERSION.
has_matching_version() {
  [[ -f "$INSTALL_DIR/.grpc-version" ]] && grep -qxF "$GRPC_VERSION" "$INSTALL_DIR/.grpc-version"
}

# clone_grpc_source ensures the gRPC source checkout at "$SOURCE_DIR" matches "$GRPC_VERSION"; if the existing checkout is for a different tag it removes and reclones the repository, otherwise it updates submodules with shallow depth.
clone_grpc_source() {
  mkdir -p "$(dirname "$SOURCE_DIR")"

  if [[ -d "$SOURCE_DIR/.git" ]]; then
    local current_tag
    current_tag="$(git -C "$SOURCE_DIR" describe --tags --exact-match 2>/dev/null || true)"
    if [[ "$current_tag" != "$GRPC_VERSION" ]]; then
      echo "Replacing existing gRPC checkout at $SOURCE_DIR to match ${GRPC_VERSION}"
      safe_remove_path "$SOURCE_DIR" "source" || exit 1
    fi
  fi

  if [[ -e "$SOURCE_DIR" && ! -d "$SOURCE_DIR/.git" ]]; then
    echo "Replacing existing non-git directory at $SOURCE_DIR before cloning gRPC"
    safe_remove_path "$SOURCE_DIR" "source" || exit 1
  fi

  if [[ -d "$SOURCE_DIR/.git" ]]; then
    git -C "$SOURCE_DIR" submodule update --init --recursive --depth 1
    return
  fi

  git clone \
    --recurse-submodules \
    --depth 1 \
    --shallow-submodules \
    --branch "$GRPC_VERSION" \
    https://github.com/grpc/grpc \
    "$SOURCE_DIR"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
  --version)
    require_option_value "$1" "${2-}"
    GRPC_VERSION="$2"
    shift 2
    ;;
  --install-dir)
    require_option_value "$1" "${2-}"
    INSTALL_DIR="$2"
    shift 2
    ;;
  --source-dir)
    require_option_value "$1" "${2-}"
    SOURCE_DIR="$2"
    shift 2
    ;;
  --build-dir)
    require_option_value "$1" "${2-}"
    BUILD_DIR="$2"
    shift 2
    ;;
  --jobs)
    require_option_value "$1" "${2-}"
    JOBS="$2"
    shift 2
    ;;
  --clean)
    CLEAN=1
    shift
    ;;
  --remove)
    REMOVE_ONLY=1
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

INSTALL_DIR="$(normalize_path_from_root "$INSTALL_DIR")"
SOURCE_DIR="$(normalize_path_from_root "$SOURCE_DIR")"
BUILD_DIR="$(normalize_path_from_root "$BUILD_DIR")"

if [[ -z "$JOBS" ]]; then
  JOBS="$(detect_jobs)"
fi

if [[ "$CLEAN" -eq 1 || "$REMOVE_ONLY" -eq 1 ]]; then
  remove_grpc_tree
fi

if [[ "$REMOVE_ONLY" -eq 1 ]]; then
  echo "Removed local gRPC toolchain from:"
  echo "  $INSTALL_DIR"
  echo "  $SOURCE_DIR"
  echo "  $BUILD_DIR"
  exit 0
fi

if ! command -v git >/dev/null 2>&1; then
  echo "git is required to bootstrap the local gRPC checkout" >&2
  exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
  echo "cmake is required to build the local gRPC toolchain" >&2
  exit 1
fi

if is_installed && has_matching_version; then
  echo "Local gRPC ${GRPC_VERSION} already available at $INSTALL_DIR"
  exit 0
fi

clone_grpc_source

mkdir -p "$BUILD_DIR" "$INSTALL_DIR"

echo "Configuring local gRPC ${GRPC_VERSION} in $BUILD_DIR"
cmake \
  -S "$SOURCE_DIR" \
  -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_CXX_STANDARD=17 \
  -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR" \
  -DgRPC_INSTALL=ON \
  -DgRPC_BUILD_CODEGEN=ON \
  -DgRPC_BUILD_GRPC_CPP_PLUGIN=ON \
  -DgRPC_BUILD_GRPC_CSHARP_PLUGIN=OFF \
  -DgRPC_BUILD_GRPC_NODE_PLUGIN=OFF \
  -DgRPC_BUILD_GRPC_OBJECTIVE_C_PLUGIN=OFF \
  -DgRPC_BUILD_GRPC_PHP_PLUGIN=OFF \
  -DgRPC_BUILD_GRPC_PYTHON_PLUGIN=OFF \
  -DgRPC_BUILD_GRPC_RUBY_PLUGIN=OFF \
  -DgRPC_BUILD_GRPCPP_OTEL_PLUGIN=OFF \
  -DgRPC_BUILD_TESTS=OFF

echo "Building local gRPC with $JOBS job(s)"
cmake --build "$BUILD_DIR" --parallel "$JOBS" --target install

printf '%s\n' "$GRPC_VERSION" > "$INSTALL_DIR/.grpc-version"

echo "Local gRPC ${GRPC_VERSION} is ready in $INSTALL_DIR"
