#!/usr/bin/env bash
set -euo pipefail

RECONFIGURE=0
PACKAGE=0
SERVE=0
CLEAN=0
PORT=8770
VERSION="0.1.0"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --reconfigure) RECONFIGURE=1; shift ;;
    --package) PACKAGE=1; shift ;;
    --serve) SERVE=1; shift ;;
    --clean) CLEAN=1; shift ;;
    --port) PORT="$2"; shift 2 ;;
    --version) VERSION="$2"; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--reconfigure] [--package] [--serve] [--port 8770] [--clean] [--version 0.1.0]"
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

if [[ -z "${EMSDK:-}" ]]; then
  for cand in "$HOME/emsdk" "/emsdk" "/opt/emsdk"; do
    if [[ -f "$cand/emsdk_env.sh" ]]; then
      export EMSDK="$cand"
      break
    fi
  done
fi
if [[ -z "${EMSDK:-}" || ! -f "$EMSDK/emsdk_env.sh" ]]; then
  echo "Error: EMSDK is not set and emsdk_env.sh was not found." >&2
  exit 1
fi

# shellcheck disable=SC1091
source "$EMSDK/emsdk_env.sh"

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

PRESET="web-wasm-release"
BUILD_DIR="$REPO_ROOT/build/$PRESET"
if [[ "$CLEAN" -eq 1 && -d "$BUILD_DIR" ]]; then
  rm -rf "$BUILD_DIR"
fi

if [[ "$RECONFIGURE" -eq 1 || ! -f "$BUILD_DIR/CMakeCache.txt" ]]; then
  cmake --preset "$PRESET" -DVCPKG_MANIFEST_INSTALL=ON
fi

cmake --build --preset "$PRESET"

BIN_DIR="$BUILD_DIR/bin"
WASM_FILE="$BIN_DIR/fps_client.wasm"
if command -v node >/dev/null 2>&1 && [[ -f "$WASM_FILE" ]]; then
  node -e "const fs=require('fs'); const b=fs.readFileSync(process.argv[1]); if(!WebAssembly.validate(b)) process.exit(1); console.log('Validated WebAssembly module:', b.length, 'bytes');" "$WASM_FILE"
fi

if [[ "$PACKAGE" -eq 1 ]]; then
  DIST_ROOT="$REPO_ROOT/dist"
  STAGE_DIR="$DIST_ROOT/web"
  rm -rf "$STAGE_DIR"
  mkdir -p "$STAGE_DIR"

  for f in fps_client.html fps_client.js fps_client.wasm fps_client.data net_transport.js favicon.ico icon-192.png icon-512.png manifest.webmanifest; do
    if [[ -f "$BIN_DIR/$f" ]]; then
      cp "$BIN_DIR/$f" "$STAGE_DIR/"
    fi
  done
  cp "$BIN_DIR/fps_client.html" "$STAGE_DIR/index.html"
  for doc in LICENSE THIRD_PARTY_NOTICES.md; do
    if [[ -f "$REPO_ROOT/$doc" ]]; then
      cp "$REPO_ROOT/$doc" "$STAGE_DIR/"
    fi
  done

  ZIP_NAME="ironline-ops-${VERSION}-web-wasm.zip"
  ZIP_PATH="$DIST_ROOT/$ZIP_NAME"
  rm -f "$ZIP_PATH"
  (cd "$STAGE_DIR" && zip -qr "$ZIP_PATH" .)
  SHA="$(sha256sum "$ZIP_PATH" | awk '{print $1}')"
  printf '%s  %s\n' "$SHA" "$ZIP_NAME" > "${ZIP_PATH}.sha256"
  echo "Packaged WebAssembly release: $ZIP_PATH (SHA256: $SHA)"
fi

if [[ "$SERVE" -eq 1 ]]; then
  echo "Serving Ironline Ops WebAssembly at http://127.0.0.1:${PORT}/fps_client.html"
  python3 -u -c "import functools, http.server; H = functools.partial(http.server.SimpleHTTPRequestHandler, directory='$BIN_DIR'); H.extensions_map = {**http.server.SimpleHTTPRequestHandler.extensions_map, '.wasm': 'application/wasm', '.js': 'application/javascript', '.data': 'application/octet-stream'}; http.server.ThreadingHTTPServer(('127.0.0.1', $PORT), H).serve_forever()"
fi
