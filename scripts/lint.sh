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

resolve_clang_format() {
  if command -v clang-format >/dev/null 2>&1; then
    command -v clang-format
    return
  fi

  if command -v xcrun >/dev/null 2>&1; then
    xcrun --find clang-format
    return
  fi

  echo "Unable to find clang-format. Install it or make it available via xcrun." >&2
  exit 1
}

collect_files() {
  if [[ "$MODE" == "staged" ]]; then
    git -C "$ROOT_DIR" diff --cached --name-only --diff-filter=ACMR
    return
  fi

  git -C "$ROOT_DIR" ls-files
}

CLANG_FORMAT="$(resolve_clang_format)"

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

  "$CLANG_FORMAT" -i "$absolute_path"
  FORMATTED_FILES+=("$relative_path")
done

if [[ "$MODE" == "staged" && "${#FORMATTED_FILES[@]}" -gt 0 ]]; then
  git -C "$ROOT_DIR" add -- "${FORMATTED_FILES[@]}"
  git -C "$ROOT_DIR" diff --cached --check
fi

echo "Linted ${#FORMATTED_FILES[@]} file(s) with $CLANG_FORMAT."
