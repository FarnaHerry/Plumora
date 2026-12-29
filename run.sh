#!/usr/bin/env bash
set -euo pipefail

root="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
mode="auto"
if [[ "${1:-}" == "--release" ]]; then
  mode="release"
  shift
elif [[ "${1:-}" == "--debug" ]]; then
  mode="debug"
  shift
fi

build_is_debug=0
if [[ -f "$root/build/CMakeCache.txt" ]] && grep -q '^CMAKE_BUILD_TYPE:STRING=Debug$' "$root/build/CMakeCache.txt"; then
  build_is_debug=1
fi

candidates=()
case "$mode" in
  release)
    if [[ "$build_is_debug" -eq 0 ]]; then
      candidates+=(
        "$root/build/Plumora"
        "$root/build/Plumora.app/Contents/MacOS/Plumora"
      )
    fi
    candidates+=(
      "$root/build/Release/Plumora"
      "$root/build/RelWithDebInfo/Plumora"
      "$root/build/Release/Plumora.app/Contents/MacOS/Plumora"
      "$root/build/RelWithDebInfo/Plumora.app/Contents/MacOS/Plumora"
      "$root/dist/bin/Plumora"
      "$root/dist/Plumora.app/Contents/MacOS/Plumora"
    )
    ;;
  debug)
    candidates+=(
      "$root/build-debug/Plumora"
      "$root/build-debug/Debug/Plumora"
      "$root/build/Debug/Plumora"
      "$root/build-debug/Plumora.app/Contents/MacOS/Plumora"
      "$root/build-debug/Debug/Plumora.app/Contents/MacOS/Plumora"
      "$root/build/Debug/Plumora.app/Contents/MacOS/Plumora"
    )
    if [[ "$build_is_debug" -eq 1 ]]; then
      candidates+=(
        "$root/build/Plumora"
        "$root/build/Plumora.app/Contents/MacOS/Plumora"
      )
    fi
    ;;
  *)
    candidates+=(
      "$root/build/Plumora"
      "$root/build/Release/Plumora"
      "$root/build/RelWithDebInfo/Plumora"
      "$root/build/Debug/Plumora"
      "$root/build-debug/Plumora"
      "$root/build-debug/Debug/Plumora"
      "$root/build/Plumora.app/Contents/MacOS/Plumora"
      "$root/build/Release/Plumora.app/Contents/MacOS/Plumora"
      "$root/build/RelWithDebInfo/Plumora.app/Contents/MacOS/Plumora"
      "$root/build/Debug/Plumora.app/Contents/MacOS/Plumora"
      "$root/build-debug/Plumora.app/Contents/MacOS/Plumora"
      "$root/build-debug/Debug/Plumora.app/Contents/MacOS/Plumora"
      "$root/dist/bin/Plumora"
      "$root/dist/Plumora.app/Contents/MacOS/Plumora"
    )
    ;;
esac

selected=""
for candidate in "${candidates[@]}"; do
  if [[ -f "$candidate" && -x "$candidate" ]]; then
    if [[ -z "$selected" || "$candidate" -nt "$selected" ]]; then
      selected="$candidate"
    fi
  fi
done

if [[ -z "$selected" ]]; then
  echo "Compiled Plumora binary not found ($mode). Build it first:" >&2
  echo "  cmake -S . -B build -DCMAKE_BUILD_TYPE=Release" >&2
  echo "  cmake --build build --config Release --target Plumora --parallel 3" >&2
  exit 1
fi

exec "$selected" "$@"
