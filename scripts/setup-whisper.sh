#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
source "$ROOT_DIR/scripts/lib/common.sh"
WHISPER_VERSION="v1.8.2"
INSTALL_DIR="${ROOT_DIR}/.deps/whisper"
SOURCE_DIR="${ROOT_DIR}/.deps/src/whisper"
BUILD_DIR="${ROOT_DIR}/.deps/build/whisper"
MODELS_DIR="${ROOT_DIR}/.deps/whisper-models"
MODEL_NAME=""
JOBS=""
CLEAN=0
REMOVE_ONLY=0

usage() {
  cat <<'EOF'
Usage: ./scripts/setup-whisper.sh [options]

Builds the repo-local whisper.cpp library used by the voice command module, and optionally
downloads GGML speech models. Acceleration is chosen per platform: Metal on macOS, CUDA on
Linux when the CUDA toolkit is present, otherwise CPU (OpenMP).

Options:
  --version <tag>        whisper.cpp git tag to install locally (default: v1.8.2)
  --model <name>         Download the GGML model <name> (e.g. large-v3-turbo-q5_0, small.en)
                         into .deps/whisper-models/ (can be combined with the build)
  --install-dir <path>   Install prefix for the local whisper.cpp build
  --source-dir <path>    Clone destination for the whisper.cpp source checkout
  --build-dir <path>     Build directory for the whisper.cpp CMake build
  --jobs <count>         Build with a specific parallel job count
  --clean                Remove the local whisper source/build/install before rebuilding
  --remove               Remove the local whisper source/build/install and exit
  --help                 Show this help text
EOF
}

is_safe_removal_target() {
  local path_to_check="$1"

  case "$path_to_check" in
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

remove_whisper_tree() {
  local removal_failed=0

  safe_remove_path "$INSTALL_DIR" "install" || removal_failed=1
  safe_remove_path "$SOURCE_DIR" "source" || removal_failed=1
  safe_remove_path "$BUILD_DIR" "build" || removal_failed=1

  return "$removal_failed"
}

is_installed() {
  compgen -G "$INSTALL_DIR/lib*/cmake/whisper/whisper-config.cmake" >/dev/null 2>&1
}

has_matching_version() {
  [[ -f "$INSTALL_DIR/.whisper-version" ]] &&
    grep -qxF "$WHISPER_VERSION" "$INSTALL_DIR/.whisper-version"
}

clone_whisper_source() {
  mkdir -p "$(dirname "$SOURCE_DIR")"

  if [[ -d "$SOURCE_DIR/.git" ]]; then
    local current_tag
    current_tag="$(git -C "$SOURCE_DIR" describe --tags --exact-match 2>/dev/null || true)"
    if [[ "$current_tag" != "$WHISPER_VERSION" ]]; then
      echo "Replacing existing whisper.cpp checkout at $SOURCE_DIR to match ${WHISPER_VERSION}"
      safe_remove_path "$SOURCE_DIR" "source" || exit 1
    fi
  fi

  if [[ -e "$SOURCE_DIR" && ! -d "$SOURCE_DIR/.git" ]]; then
    echo "Replacing existing non-git directory at $SOURCE_DIR before cloning whisper.cpp"
    safe_remove_path "$SOURCE_DIR" "source" || exit 1
  fi

  if [[ -d "$SOURCE_DIR/.git" ]]; then
    return
  fi

  git clone \
    --depth 1 \
    --branch "$WHISPER_VERSION" \
    https://github.com/ggml-org/whisper.cpp \
    "$SOURCE_DIR"
}

download_model() {
  local model="$1"
  local model_file="ggml-${model}.bin"
  local model_path="${MODELS_DIR}/${model_file}"
  local model_url="https://huggingface.co/ggerganov/whisper.cpp/resolve/main/${model_file}"

  if [[ -f "$model_path" ]]; then
    echo "Model already present: $model_path"
    return 0
  fi

  mkdir -p "$MODELS_DIR"
  echo "Downloading ${model_file} from Hugging Face"
  if command -v curl >/dev/null 2>&1; then
    curl -L --fail --progress-bar -o "${model_path}.partial" "$model_url"
  elif command -v wget >/dev/null 2>&1; then
    wget --show-progress -O "${model_path}.partial" "$model_url"
  else
    echo "curl or wget is required to download whisper models" >&2
    exit 1
  fi
  mv "${model_path}.partial" "$model_path"
  echo "Model ready: $model_path"
}

while [[ $# -gt 0 ]]; do
  case "$1" in
  --version)
    e2c_require_option_value "$1" "${2-}"
    WHISPER_VERSION="$2"
    shift 2
    ;;
  --model)
    e2c_require_option_value "$1" "${2-}"
    MODEL_NAME="$2"
    shift 2
    ;;
  --install-dir)
    e2c_require_option_value "$1" "${2-}"
    INSTALL_DIR="$2"
    shift 2
    ;;
  --source-dir)
    e2c_require_option_value "$1" "${2-}"
    SOURCE_DIR="$2"
    shift 2
    ;;
  --build-dir)
    e2c_require_option_value "$1" "${2-}"
    BUILD_DIR="$2"
    shift 2
    ;;
  --jobs)
    e2c_require_option_value "$1" "${2-}"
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

INSTALL_DIR="$(e2c_normalize_path_from_root "$INSTALL_DIR")"
SOURCE_DIR="$(e2c_normalize_path_from_root "$SOURCE_DIR")"
BUILD_DIR="$(e2c_normalize_path_from_root "$BUILD_DIR")"
MODELS_DIR="$(e2c_normalize_path_from_root "$MODELS_DIR")"

if [[ -z "$JOBS" ]]; then
  JOBS="$(e2c_detect_jobs)"
fi

if [[ "$CLEAN" -eq 1 || "$REMOVE_ONLY" -eq 1 ]]; then
  if ! remove_whisper_tree; then
    echo "Failed to remove one or more local whisper paths" >&2
    exit 1
  fi
fi

if [[ "$REMOVE_ONLY" -eq 1 ]]; then
  echo "Removed local whisper.cpp from:"
  echo "  $INSTALL_DIR"
  echo "  $SOURCE_DIR"
  echo "  $BUILD_DIR"
  exit 0
fi

if [[ -n "$MODEL_NAME" ]]; then
  download_model "$MODEL_NAME"
fi

if is_installed && has_matching_version; then
  echo "Local whisper.cpp ${WHISPER_VERSION} already available at $INSTALL_DIR"
  exit 0
fi

if ! command -v git >/dev/null 2>&1; then
  echo "git is required to bootstrap the local whisper.cpp checkout" >&2
  exit 1
fi

if ! command -v cmake >/dev/null 2>&1; then
  echo "cmake is required to build the local whisper.cpp library" >&2
  exit 1
fi

clone_whisper_source

ACCELERATION="CPU (OpenMP)"
PLATFORM_FLAGS=()
case "$(uname -s)" in
Darwin)
  PLATFORM_FLAGS+=(-DGGML_METAL=ON -DGGML_METAL_EMBED_LIBRARY=ON)
  ACCELERATION="Metal"
  ;;
Linux)
  if command -v nvcc >/dev/null 2>&1; then
    PLATFORM_FLAGS+=(-DGGML_CUDA=ON)
    ACCELERATION="CUDA"
  fi
  ;;
esac

mkdir -p "$BUILD_DIR" "$INSTALL_DIR"

echo "Configuring local whisper.cpp ${WHISPER_VERSION} in $BUILD_DIR (${ACCELERATION})"
cmake \
  -S "$SOURCE_DIR" \
  -B "$BUILD_DIR" \
  -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX="$INSTALL_DIR" \
  -DBUILD_SHARED_LIBS=OFF \
  -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DWHISPER_BUILD_TESTS=OFF \
  -DWHISPER_BUILD_EXAMPLES=OFF \
  -DWHISPER_BUILD_SERVER=OFF \
  "${PLATFORM_FLAGS[@]}"

echo "Building local whisper.cpp with $JOBS job(s)"
cmake --build "$BUILD_DIR" --parallel "$JOBS" --target install

# whisper-config.cmake's set_and_check requires bin/ to exist, but nothing installs there
# when the examples/server are disabled.
mkdir -p "$INSTALL_DIR/bin"

printf '%s\n' "$WHISPER_VERSION" > "$INSTALL_DIR/.whisper-version"

echo "Local whisper.cpp ${WHISPER_VERSION} is ready in $INSTALL_DIR (acceleration: ${ACCELERATION})"
if [[ -z "$MODEL_NAME" ]]; then
  echo "Tip: download the default speech model with:"
  echo "  ./scripts/setup-whisper.sh --model large-v3-turbo-q5_0"
fi
