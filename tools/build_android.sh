#!/usr/bin/env bash
set -euo pipefail

FORMAT="apk"
DEBUG_SIGN=0
PACKAGE=0
CLEAN=0
VERSION="0.1.0"
KEYSTORE_PATH="${ANDROID_KEYSTORE_PATH:-}"
KEYSTORE_PASSWORD="${ANDROID_KEYSTORE_PASSWORD:-}"
KEY_ALIAS="${ANDROID_KEY_ALIAS:-}"
KEY_PASSWORD="${ANDROID_KEY_PASSWORD:-}"

while [[ $# -gt 0 ]]; do
  case "$1" in
    --format) FORMAT="$2"; shift 2 ;;
    --debug-sign) DEBUG_SIGN=1; shift ;;
    --package) PACKAGE=1; shift ;;
    --clean) CLEAN=1; shift ;;
    --version) VERSION="$2"; shift 2 ;;
    --keystore) KEYSTORE_PATH="$2"; shift 2 ;;
    -h|--help)
      echo "Usage: $0 [--format apk|aab|both] [--debug-sign] [--package] [--clean] [--version 0.1.0] [--keystore path]"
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

export ANDROID_HOME="${ANDROID_HOME:-${ANDROID_SDK_ROOT:-$HOME/Android/Sdk}}"
export ANDROID_SDK_ROOT="$ANDROID_HOME"
if [[ -z "${ANDROID_NDK_HOME:-}" ]]; then
  if [[ -d "$ANDROID_HOME/ndk/26.3.11579264" ]]; then
    export ANDROID_NDK_HOME="$ANDROID_HOME/ndk/26.3.11579264"
  else
    export ANDROID_NDK_HOME="$(ls -d "$ANDROID_HOME"/ndk/* 2>/dev/null | sort -V | tail -n 1 || true)"
  fi
fi
if [[ -z "${ANDROID_NDK_HOME:-}" || ! -d "$ANDROID_NDK_HOME" ]]; then
  echo "Error: ANDROID_NDK_HOME not found under $ANDROID_HOME/ndk" >&2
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

ANDROID_DIR="$REPO_ROOT/game/platforms/android"
JAVA_ROOT="$ANDROID_DIR/app/src/main/java"
if [[ ! -f "$JAVA_ROOT/org/libsdl/app/SDLActivity.java" ]]; then
  mkdir -p "$JAVA_ROOT"
  TMP_SDL="$(mktemp /tmp/sdl3-XXXXXX.tar.gz)"
  curl -fsSL "https://github.com/libsdl-org/SDL/archive/refs/tags/release-3.4.8.tar.gz" -o "$TMP_SDL"
  tar -xzf "$TMP_SDL" -C "$JAVA_ROOT" --strip-components=6 "SDL-release-3.4.8/android-project/app/src/main/java/org/libsdl/app"
  rm -f "$TMP_SDL"
fi

CMAKE_BIN="$(command -v cmake)"
CMAKE_DIR="$(dirname "$(dirname "$CMAKE_BIN")")"
printf 'sdk.dir=%s\ncmake.dir=%s\n' "$ANDROID_HOME" "$CMAKE_DIR" > "$ANDROID_DIR/local.properties"

if [[ "$CLEAN" -eq 1 ]]; then
  rm -rf "$ANDROID_DIR/.cxx" "$ANDROID_DIR/app/.cxx" "$ANDROID_DIR/app/build" "$ANDROID_DIR/build"
fi

HAS_RELEASE_KEY=0
if [[ -n "$KEYSTORE_PATH" && -f "$KEYSTORE_PATH" ]]; then
  HAS_RELEASE_KEY=1
  export ANDROID_KEYSTORE_PATH="$(cd "$(dirname "$KEYSTORE_PATH")" && pwd)/$(basename "$KEYSTORE_PATH")"
  export ANDROID_KEYSTORE_PASSWORD="$KEYSTORE_PASSWORD"
  export ANDROID_KEY_ALIAS="$KEY_ALIAS"
  export ANDROID_KEY_PASSWORD="${KEY_PASSWORD:-$KEYSTORE_PASSWORD}"
else
  unset ANDROID_KEYSTORE_PATH || true
fi

GRADLE_CMD="gradle"
if [[ -x "$ANDROID_DIR/gradlew" ]]; then
  GRADLE_CMD="$ANDROID_DIR/gradlew"
elif ! command -v gradle >/dev/null 2>&1; then
  GRADLE_HOME_BIN="$HOME/.gradle/gradle-8.7"
  if [[ ! -x "$GRADLE_HOME_BIN/bin/gradle" ]]; then
    echo "Installing Gradle 8.7..."
    mkdir -p "$HOME/.gradle"
    TMP_GRADLE="$(mktemp /tmp/gradle-8.7-XXXXXX.zip)"
    curl -fsSL "https://services.gradle.org/distributions/gradle-8.7-bin.zip" -o "$TMP_GRADLE"
    unzip -q -o "$TMP_GRADLE" -d "$HOME/.gradle"
    rm -f "$TMP_GRADLE"
  fi
  GRADLE_CMD="$GRADLE_HOME_BIN/bin/gradle"
fi

TASKS=()
case "$FORMAT" in
  apk) TASKS=(assembleRelease) ;;
  aab) TASKS=(bundleRelease) ;;
  both) TASKS=(assembleRelease bundleRelease) ;;
  *) echo "Unsupported format: $FORMAT" >&2; exit 1 ;;
esac

"$GRADLE_CMD" -p "$ANDROID_DIR" "${TASKS[@]}" --console=plain --no-daemon

BUILD_TOOLS_DIR="$(ls -d "$ANDROID_HOME"/build-tools/* | sort -V | tail -n 1)"
APKSIGNER="$BUILD_TOOLS_DIR/apksigner"
ZIPALIGN="$BUILD_TOOLS_DIR/zipalign"
DIST_DIR="$REPO_ROOT/dist/android"
mkdir -p "$DIST_DIR"

ARTIFACTS=()

if [[ "$FORMAT" == "apk" || "$FORMAT" == "both" ]]; then
  APK_OUT="$ANDROID_DIR/app/build/outputs/apk/release"
  if [[ -f "$APK_OUT/app-release.apk" ]]; then
    DEST="$DIST_DIR/ironline-ops-${VERSION}-android-arm64.apk"
    cp "$APK_OUT/app-release.apk" "$DEST"
    "$APKSIGNER" verify --print-certs "$DEST"
    ARTIFACTS+=("$DEST")
  elif [[ -f "$APK_OUT/app-release-unsigned.apk" ]]; then
    if [[ "$DEBUG_SIGN" -eq 1 ]]; then
      mkdir -p "$HOME/.android"
      DEBUG_KS="$HOME/.android/debug.keystore"
      if [[ ! -f "$DEBUG_KS" ]]; then
        keytool -genkeypair -v -keystore "$DEBUG_KS" -storepass android -alias androiddebugkey \
          -keypass android -keyalg RSA -keysize 2048 -validity 10000 -dname "CN=Android Debug,O=Android,C=US"
      fi
      ALIGNED="$APK_OUT/app-release-aligned.apk"
      DEST="$DIST_DIR/ironline-ops-${VERSION}-android-arm64-debugsigned.apk"
      "$ZIPALIGN" -f -p 4 "$APK_OUT/app-release-unsigned.apk" "$ALIGNED"
      "$APKSIGNER" sign --ks "$DEBUG_KS" --ks-pass pass:android --ks-key-alias androiddebugkey \
        --key-pass pass:android --out "$DEST" "$ALIGNED"
      rm -f "$ALIGNED"
      "$APKSIGNER" verify --print-certs "$DEST"
      ARTIFACTS+=("$DEST")
    else
      DEST="$DIST_DIR/ironline-ops-${VERSION}-android-arm64-unsigned.apk"
      cp "$APK_OUT/app-release-unsigned.apk" "$DEST"
      ARTIFACTS+=("$DEST")
    fi
  fi
fi

if [[ "$FORMAT" == "aab" || "$FORMAT" == "both" ]]; then
  AAB_BUILT="$ANDROID_DIR/app/build/outputs/bundle/release/app-release.aab"
  if [[ -f "$AAB_BUILT" ]]; then
    SUFFIX=""
    if [[ "$HAS_RELEASE_KEY" -eq 0 ]]; then
      SUFFIX="-unsigned"
    fi
    DEST="$DIST_DIR/ironline-ops-${VERSION}-android-arm64${SUFFIX}.aab"
    cp "$AAB_BUILT" "$DEST"
    ARTIFACTS+=("$DEST")
  fi
fi

if [[ "$PACKAGE" -eq 1 ]]; then
  for art in "${ARTIFACTS[@]}"; do
    SHA="$(sha256sum "$art" | awk '{print $1}')"
    printf '%s  %s\n' "$SHA" "$(basename "$art")" > "${art}.sha256"
    echo "Packaged Android artifact: $art (SHA256: $SHA)"
  done
fi
