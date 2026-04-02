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

# remove_grpc_tree removes the local gRPC install, source, and build directories recursively and forcefully.
remove_grpc_tree() {
  rm -rf "$INSTALL_DIR" "$SOURCE_DIR" "$BUILD_DIR"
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
      rm -rf "$SOURCE_DIR"
    fi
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
    GRPC_VERSION="$2"
    shift 2
    ;;
  --install-dir)
    INSTALL_DIR="$2"
    shift 2
    ;;
  --source-dir)
    SOURCE_DIR="$2"
    shift 2
    ;;
  --build-dir)
    BUILD_DIR="$2"
    shift 2
    ;;
  --jobs)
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
