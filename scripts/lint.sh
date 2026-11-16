#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
MODE="staged"

usage() {
  cat <<'EOF'
Usage: ./scripts/lint.sh [--staged|--all]

Options:
  --staged   Format staged C/C++ files and restage them (default)
  --all      Format all tracked C/C++ files
  --help     Show this help text
EOF
}

while [[ $# -gt 0 ]]; do
  case "$1" in
  --staged)
    MODE="staged"
    shift
    ;;
  --all)
    MODE="all"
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

# Pinned to match CI (.github/workflows/build-checks.yml). clang-format output differs between
# releases (even Apple's 21.0 vs LLVM 21.1), so any other version can produce a tree that passes
# locally but fails the CI formatting check.
CLANG_FORMAT_VERSION="21.1.6"
CLANG_FORMAT_CMD=()

resolve_clang_format() {
  local candidate

  for candidate in clang-format "clang-format-${CLANG_FORMAT_VERSION%%.*}"; do
    if command -v "$candidate" >/dev/null 2>&1 &&
      "$candidate" --version | grep -qF "version ${CLANG_FORMAT_VERSION}"; then
      CLANG_FORMAT_CMD=("$(command -v "$candidate")")
      return
    fi
  done

  if command -v uvx >/dev/null 2>&1; then
    CLANG_FORMAT_CMD=(uvx --quiet --from "clang-format==${CLANG_FORMAT_VERSION}" clang-format)
    return
  fi

  if command -v clang-format >/dev/null 2>&1; then
    CLANG_FORMAT_CMD=("$(command -v clang-format)")
  elif command -v xcrun >/dev/null 2>&1 && xcrun --find clang-format >/dev/null 2>&1; then
    CLANG_FORMAT_CMD=("$(xcrun --find clang-format)")
  else
    echo "Unable to find clang-format ${CLANG_FORMAT_VERSION}. Install it with" \
      "'pipx install clang-format==${CLANG_FORMAT_VERSION}' (or install uv)." >&2
    exit 1
  fi

  echo "warning: using $("${CLANG_FORMAT_CMD[@]}" --version | head -n 1); CI uses" \
    "clang-format ${CLANG_FORMAT_VERSION}, so formatting may not match. Install it with" \
    "'pipx install clang-format==${CLANG_FORMAT_VERSION}' or install uv." >&2
}

collect_files() {
  if [[ "$MODE" == "staged" ]]; then
    git -C "$ROOT_DIR" diff --cached --name-only --diff-filter=ACMR
    return
  fi

  git -C "$ROOT_DIR" ls-files
}

resolve_clang_format

FILES=()
while IFS= read -r file_path; do
  if [[ -n "$file_path" ]]; then
    FILES+=("$file_path")
  fi
done < <(collect_files | grep -E '\.(c|cc|cpp|cxx|h|hpp)$' || true)

if [[ "${#FILES[@]}" -eq 0 ]]; then
  echo "No C/C++ files to lint."
  exit 0
fi

FORMATTED_FILES=()

for relative_path in "${FILES[@]}"; do
  absolute_path="$ROOT_DIR/$relative_path"

  if [[ ! -f "$absolute_path" ]]; then
    continue
  fi

  "${CLANG_FORMAT_CMD[@]}" -i "$absolute_path"
  FORMATTED_FILES+=("$relative_path")
done

if [[ "$MODE" == "staged" && "${#FORMATTED_FILES[@]}" -gt 0 ]]; then
  git -C "$ROOT_DIR" add -- "${FORMATTED_FILES[@]}"
  git -C "$ROOT_DIR" diff --cached --check
fi

echo "Linted ${#FORMATTED_FILES[@]} file(s) with ${CLANG_FORMAT_CMD[*]}."
