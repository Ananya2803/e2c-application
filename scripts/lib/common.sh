#!/usr/bin/env bash

e2c_detect_jobs() {
  local jobs=""

  if command -v nproc >/dev/null 2>&1; then
    if jobs="$(nproc 2>/dev/null)" && [[ -n "$jobs" ]]; then
      printf '%s\n' "$jobs"
      return
    fi
  fi

  if command -v sysctl >/dev/null 2>&1; then
    if jobs="$(sysctl -n hw.ncpu 2>/dev/null)" && [[ -n "$jobs" ]]; then
      printf '%s\n' "$jobs"
      return
    fi
  fi

  echo 4
}

e2c_normalize_path_from_root() {
  # ROOT_DIR is required only when normalizing a relative path.
  local raw_path="$1"
  local absolute_path=""

  if [[ -z "$raw_path" ]]; then
    printf '%s\n' ""
    return
  fi

  if [[ "$raw_path" == /* ]]; then
    absolute_path="$raw_path"
  else
    if [[ -z "${ROOT_DIR:-}" ]]; then
      printf 'ROOT_DIR must be set before calling e2c_normalize_path_from_root with a relative path\n' >&2
      return 1
    fi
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

# The sourcing script should provide usage() so option errors can print help text.
e2c_require_option_value() {
  local option_name="$1"
  local option_value="${2-}"

  if [[ -z "$option_value" || "$option_value" == -* ]]; then
    echo "Missing value for ${option_name}" >&2
    if declare -F usage >/dev/null 2>&1; then
      usage >&2
    else
      echo "usage() is not defined for this script" >&2
    fi
    exit 1
  fi
}

# e2c_reset_stale_cmake_cache drops the CMake cache of <build-dir> when it references absolute
# paths that no longer exist: a removed macOS SDK after an Xcode update, or a package-manager
# keg (e.g. /opt/homebrew/Cellar/openssl@3/3.6.3) that an upgrade deleted. Reconfiguring on top
# of such a cache fails or links against libraries that are gone. Object files are kept, so the
# next build stays incremental.
e2c_reset_stale_cmake_cache() {
  local build_dir="$1"
  local cache_file="$build_dir/CMakeCache.txt"
  local entry value

  [[ -f "$cache_file" ]] || return 0

  while IFS= read -r entry; do
    value="${entry#*=}"
    case "$value" in
    "" | *-NOTFOUND | *";"*) continue ;;
    esac
    [[ "$value" == /* ]] || continue

    if [[ ! -e "$value" ]]; then
      echo "CMake cache in $build_dir references a missing path (${entry%%=*} -> $value);" \
        "reconfiguring from scratch"
      rm -rf -- "$cache_file" "$build_dir/CMakeFiles"
      return 0
    fi
  done < <(grep -E '^(CMAKE_OSX_SYSROOT:[A-Z]+|[A-Za-z0-9_.+-]+:FILEPATH|[A-Za-z0-9_.+-]+_DIR:PATH)=' \
    "$cache_file")
}
