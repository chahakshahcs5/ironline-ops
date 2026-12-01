#!/usr/bin/env bash
set -euo pipefail

PRESET="linux-x64-release"
RECONFIGURE=0
RUN_TESTS=0
SMOKE_TEST=0
PACKAGE=0
CLEAN=0
VERSION="0.1.0"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --preset) PRESET="$2"; shift 2 ;;
    --server-only) PRESET="linux-server-release"; shift ;;
    --reconfigure) RECONFIGURE=1; shift ;;
    --run-tests) RUN_TESTS=1; shift ;;
    --smoke-test) SMOKE_TEST=1; shift ;;
    --package) PACKAGE=1; shift ;;
    --clean) CLEAN=1; shift ;;
    --version) VERSION="$2"; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--preset linux-x64-release|linux-server-release] [--server-only] [--reconfigure] [--run-tests] [--smoke-test] [--package] [--clean] [--version 0.1.0]"
      exit 0
      ;;
    *) echo "Unknown argument: $1" >&2; exit 1 ;;
  esac
done

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/.." && pwd)"
cd "$REPO_ROOT"

if [[ -z "${VCPKG_ROOT:-}" ]]; then
  for cand in "$HOME/vcpkg" "/usr/local/share/vcpkg" "/opt/vcpkg"; do
    if [[ -f "$cand/scripts/buildsystems/vcpkg.cmake" ]]; then
      export VCPKG_ROOT="$cand"
      break
    fi
  done
fi
if [[ -z "${VCPKG_ROOT:-}" || ! -f "$VCPKG_ROOT/scripts/buildsystems/vcpkg.cmake" ]]; then
  echo "Error: VCPKG_ROOT is not set and vcpkg.cmake was not found." >&2
  exit 1
fi

SHADERC_BIN="$REPO_ROOT/tools/bin/linux/shaderc"
if [[ ! -x "$SHADERC_BIN" ]]; then
  echo "Downloading bgfx host tools (linux)..."
  mkdir -p "$REPO_ROOT/tools/bin/linux"
  BGFX_VER="1.129.8940-496"
  TMP_TGZ="$(mktemp /tmp/bgfx-tools-XXXXXX.tar.gz)"
  curl -fsSL "https://github.com/bkaradzic/bgfx.cmake/releases/download/v${BGFX_VER}/bgfx.cmake.binary.linux.v${BGFX_VER}.tar.gz" -o "$TMP_TGZ"
  tar -xzf "$TMP_TGZ" -C "$REPO_ROOT/tools/bin/linux" --strip-components=2 \
    "bgfx.cmake/bin/shaderc" "bgfx.cmake/bin/geometryc" "bgfx.cmake/bin/texturec"
  chmod +x "$REPO_ROOT/tools/bin/linux/"*
  rm -f "$TMP_TGZ"
fi

BUILD_DIR="$REPO_ROOT/build/$PRESET"
if [[ "$CLEAN" -eq 1 && -d "$BUILD_DIR" ]]; then
  rm -rf "$BUILD_DIR"
fi

if [[ "$RECONFIGURE" -eq 1 || ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
  cmake --preset "$PRESET" -DVCPKG_MANIFEST_INSTALL=ON
else
  cmake -B "$BUILD_DIR" -DVCPKG_MANIFEST_INSTALL=OFF
fi

cmake --build --preset "$PRESET"

if [[ "$RUN_TESTS" -eq 1 ]]; then
  ctest --preset "$PRESET" --output-on-failure --timeout 120
fi

BIN_DIR="$BUILD_DIR/bin"
if [[ "$SMOKE_TEST" -eq 1 ]]; then
  if [[ -x "$BIN_DIR/fps_dedicated_server" ]]; then
    "$BIN_DIR/fps_dedicated_server" --no-backend --bots 2 --max-ticks 60
  fi
  if [[ -x "$BIN_DIR/fps_client" && -n "${DISPLAY:-}${WAYLAND_DISPLAY:-}" ]]; then
    "$BIN_DIR/fps_client" --smoke-test-frames 10
  fi
fi

if [[ "$PACKAGE" -eq 1 ]]; then
  DIST_ROOT="$REPO_ROOT/dist"
  PKG_SUFFIX="linux-x64"
  if [[ "$PRESET" == "linux-server-release" ]]; then
    PKG_SUFFIX="linux-dedicated-server"
  fi
  STAGE_DIR="$DIST_ROOT/${PKG_SUFFIX}/ironline-ops"
  rm -rf "$STAGE_DIR"
  mkdir -p "$STAGE_DIR"

  for bin in fps_client fps_dedicated_server; do
    if [[ -x "$BIN_DIR/$bin" ]]; then
      cp "$BIN_DIR/$bin" "$STAGE_DIR/"
    fi
  done
  find "$BIN_DIR" -maxdepth 1 -name '*.so*' -exec cp -P {} "$STAGE_DIR/" \;

  mkdir -p "$STAGE_DIR/assets"
  cp -a "$REPO_ROOT/assets/." "$STAGE_DIR/assets/"
  rm -rf "$STAGE_DIR/assets/shaders/compiled/dx11" "$STAGE_DIR/assets/shaders/compiled/essl"

  if [[ "$PRESET" != "linux-server-release" ]]; then
    cp "$REPO_ROOT/game/platforms/linux/ironline-ops.desktop" "$STAGE_DIR/"
    cp "$REPO_ROOT/game/platforms/linux/ironline-ops.png" "$STAGE_DIR/"
  fi
  for doc in LICENSE THIRD_PARTY_NOTICES.md README.md; do
    if [[ -f "$REPO_ROOT/$doc" ]]; then
      cp "$REPO_ROOT/$doc" "$STAGE_DIR/"
    fi
  done

  TAR_NAME="ironline-ops-${VERSION}-${PKG_SUFFIX}.tar.gz"
  TAR_PATH="$DIST_ROOT/$TAR_NAME"
  tar -czf "$TAR_PATH" -C "$DIST_ROOT/${PKG_SUFFIX}" "ironline-ops"
  SHA="$(sha256sum "$TAR_PATH" | awk '{print $1}')"
  printf '%s  %s\n' "$SHA" "$TAR_NAME" > "${TAR_PATH}.sha256"
  echo "Packaged Linux release: $TAR_PATH (SHA256: $SHA)"
fi
