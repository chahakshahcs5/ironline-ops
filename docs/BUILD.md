# Build & Packaging Guide (`Ironline Ops`)

## Prerequisites (All Platforms)
- **Git** & **Git LFS** (`git lfs install && git lfs pull`)
- **CMake 3.25+** and **Ninja**
- **vcpkg** (`VCPKG_ROOT` set or Visual Studio BuildTools bundled `vcpkg`)
- **Python 3.10+** (for map/asset/icon tooling) and **Node.js 22+** (for backend and WASM verification)

Each target isolates its own `vcpkg` installed tree so switching targets never invalidates another platform's packages:
- Windows / Linux desktop: `vcpkg_installed/`
- WebAssembly (`wasm32-emscripten`): `vcpkg_installed_web/`
- Android (`arm64-android`): `vcpkg_installed_android/`

---

## 1. Windows (`x64`, MSVC)

Requires Visual Studio 2022/2026 BuildTools or IDE with Desktop C++ workload.

```powershell
# Debug build + CTest suite + 10-frame DX11 client & headless server smoke tests
.\tools\build_win.ps1 -Preset windows-x64-debug -Reconfigure -RunTests -SmokeTest

# Release build + tests + zip package (+ optional Authenticode signing via -CertPfxPath)
.\tools\build_win.ps1 -Preset windows-x64-release -Reconfigure -RunTests -SmokeTest -Package
```

Output package: `dist/ironline-ops-<version>-windows-x64.zip` + `.sha256`.

---

## 2. Linux (`x64`)

Install X11/Wayland/OpenGL/ALSA/PulseAudio development headers on Debian/Ubuntu:

```bash
sudo apt-get update && sudo apt-get install -y \
  ninja-build pkg-config libx11-dev libxext-dev libxrandr-dev libxinerama-dev \
  libxcursor-dev libxi-dev libxfixes-dev libxss-dev libwayland-dev libxkbcommon-dev \
  libgl1-mesa-dev libglu1-mesa-dev libasound2-dev libpulse-dev libudev-dev libdbus-1-dev
```

```bash
# Full Client + Dedicated Server + CTest + Package
./tools/build_linux.sh --preset linux-x64-release --reconfigure --run-tests --smoke-test --package

# Dedicated Headless Server only
./tools/build_linux.sh --server-only --reconfigure --run-tests --smoke-test --package
```

---

## 3. WebAssembly (`wasm32-emscripten`)

Requires **Emscripten SDK `3.1.64+`** (`EMSDK` set, e.g. `C:\emsdk` or `~/emsdk`).

```powershell
.\tools\build_web.ps1 -Reconfigure -Package -Serve
```
```bash
./tools/build_web.sh --reconfigure --package --serve
```

Open `http://127.0.0.1:8770/fps_client.html` in a WebGL 2 capable browser. Deployable static files are staged in `dist/web/` and zipped into `dist/ironline-ops-<version>-web-wasm.zip`.

---

## 4. Android (`arm64-v8a` APK & AAB)

Requires:
- **JDK 17** (`JAVA_HOME`)
- **Android SDK 34** (`ANDROID_HOME`, `platforms;android-34`, `build-tools;34.0.0`, `platform-tools`)
- **Android NDK `26.3.11579264`** (`ANDROID_NDK_HOME`, API level `28+`)
- **Gradle `8.7+`** (or wrapper)

```powershell
# Build & debug-sign APK, package checksum, and install onto USB ADB device
.\tools\build_android.ps1 -Format apk -DebugSign -Package -Install
```
```bash
# Release signed APK + AAB (when ANDROID_KEYSTORE_PATH / PASSWORD / ALIAS env vars are exported)
./tools/build_android.sh --format both --package
```

Note: `FpsActivity` defaults bgfx to OpenGL ES 3.0 (`essl`) for broad Android driver stability and loads `SDL3` statically inside `libmain.so`.

---

## 5. Backend & All-in-One Verification

```bash
# Backend build + unit/soak tests + archive
./tools/build_backend.sh --run-tests --package

# Full repository verification sweep
./tools/verify_all.sh --package
```
