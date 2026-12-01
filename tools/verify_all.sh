#!/usr/bin/env bash
set -euo pipefail

INCLUDE_WEB=1
INCLUDE_ANDROID=0
PACKAGE=0
VERSION="0.1.0"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --skip-web) INCLUDE_WEB=0; shift ;;
    --include-android) INCLUDE_ANDROID=1; shift ;;
    --package) PACKAGE=1; shift ;;
    --version) VERSION="$2"; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--skip-web] [--include-android] [--package] [--version 0.1.0]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 1 ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$REPO_ROOT"

PKG_FLAG=()
if [[ "$PACKAGE" -eq 1 ]]; then
  PKG_FLAG=(--package --version "$VERSION")
fi

echo "=== 1/5 Validating Maps, GLBs & Audio ==="
python3 tools/map_tools/validate_maps.py

echo "=== 2/5 Building & Testing NestJS Backend ==="
"$SCRIPT_DIR/build_backend.sh" --run-tests "${PKG_FLAG[@]}"

echo "=== 3/5 Building & Testing Linux Client + Dedicated Server ==="
"$SCRIPT_DIR/build_linux.sh" --preset linux-x64-release --reconfigure --run-tests --smoke-test "${PKG_FLAG[@]}"

if [[ "$INCLUDE_WEB" -eq 1 ]]; then
  echo "=== 4/5 Building & Validating WebAssembly ==="
  "$SCRIPT_DIR/build_web.sh" "${PKG_FLAG[@]}"
fi

if [[ "$INCLUDE_ANDROID" -eq 1 ]]; then
  echo "=== 5/5 Building & Signing Android arm64 ==="
  "$SCRIPT_DIR/build_android.sh" --format apk --debug-sign "${PKG_FLAG[@]}"
fi

echo "All requested Ironline Ops checks completed cleanly."
