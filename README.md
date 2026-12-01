<div align="center">
  <img src="assets/textures/app_icon_512.png" alt="Ironline Ops Logo" width="140" />
  <h1>Ironline Ops</h1>
  <p><strong>Cross-Platform 3D Tactical FPS/TPS Shooter &amp; Authoritative Multiplayer Engine</strong></p>
  <p>
    <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-blue.svg" alt="MIT License" /></a>
    <img src="https://img.shields.io/badge/C%2B%2B-20-00599C.svg" alt="C++20" />
    <img src="https://img.shields.io/badge/Platforms-Windows%20%7C%20Linux%20%7C%20WebAssembly%20%7C%20Android-2ea44f.svg" alt="Platforms" />
    <img src="https://img.shields.io/badge/Backend-NestJS%20%7C%20PostgreSQL%20%7C%20Valkey-e0234e.svg" alt="Backend" />
  </p>
</div>

---

**Ironline Ops** is a permissive open-source (`MIT`) cross-platform 3D tactical arena shooter built with **C++20**, **SDL3**, **bgfx**, **Jolt Physics**, **ozz-animation**, **Recast/Detour**, **Dear ImGui**, **miniaudio**, and **ENet**, paired with a headless dedicated server and a **NestJS / PostgreSQL / Valkey** online backend.

> **Open Source & Commercial-Friendly (`MIT`)**: Anyone is free to use, modify, redistribute, publish, or sell the software and derivative products under the terms of the [MIT License](LICENSE). See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) for upstream open-source library and CC0 asset notices.

---

## Supported Platforms & Targets

| Target | Executable / Package | Rendering & Audio | Networking | Build Script |
|---|---|---|---|---|
| **Windows (`x64`)** | `fps_client.exe` + `fps_dedicated_server.exe` | Direct3D 11 / D3D12 / Vulkan, WASAPI | ENet UDP + LAN + HTTPS | [`tools/build_win.ps1`](tools/build_win.ps1) |
| **Linux (`x64`)** | `fps_client` + `fps_dedicated_server` | Vulkan / OpenGL, Pulse/ALSA | ENet UDP + LAN + HTTPS | [`tools/build_linux.sh`](tools/build_linux.sh) |
| **WebAssembly (`wasm32`)** | `fps_client.html` / `.js` / `.wasm` / `.data` | WebGL 2 (`essl`), Web Audio | WebTransport / WebSocket / WebRTC | [`tools/build_web.ps1`](tools/build_web.ps1) / [`build_web.sh`](tools/build_web.sh) |
| **Android (`arm64-v8a`)** | `com.ironlineops.game` (`.apk` / `.aab`) | OpenGL ES 3.0+ (`essl`), AAudio | ENet UDP + LAN + HTTPS | [`tools/build_android.ps1`](tools/build_android.ps1) / [`build_android.sh`](tools/build_android.sh) |
| **Backend API** | NestJS (`ironline-ops-backend`) | — | REST / Auth / Matchmaking | [`tools/build_backend.ps1`](tools/build_backend.ps1) / [`build_backend.sh`](tools/build_backend.sh) |

---

## Core Features

- **Perspective-Agnostic Simulation**: Fixed-timestep `60 Hz` client / configurable `60`/`128 Hz` dedicated server simulation decoupled from render frame rate; seamless toggle between first-person viewmodels and third-person shoulder camera (`V`).
- **Tactical Movement & Abilities**: Sprint, crouch, prone (`Z`), ledge mantle/vault, wall-run & wall-jump, slide-hop momentum, leaning (`Q`/`E`), and **7 operators** with active abilities (`K` — Field Medic, Tactical Dash, Shield Wall, Corrosive Cloud, Active Cloak, Holo-Decoy Dash, Breach Charge).
- **Weapons, Gunsmith & Combat**: Data-driven catalog of **111 weapons** across 9 categories (assault rifles, SMGs, shotguns, snipers/DMRs, LMGs, launchers, pistols, melee, grenades), **27 attachments** (optics, barrels, magazines, grips, lasers, ammo types), **6 throwables** (frag, smoke, flashbang, thermite, decoy, EMP), C4, riot shield, armor plates, bleed-out/revives, and killcam/POTG replay.
- **19 Game Modes & 9 Arenas**: TDM, FFA, Domination, Hardpoint, Search & Destroy, Capture the Flag, Gun Game, Kill Confirmed, Tactical Economy, Wave Survival, Infection, Extraction, One in the Chamber, Gunfight (2v2), Payload Convoy, VIP Escort, Firing Range, Practice, and Custom Match across 9 arenas with Recast/Detour AI bots and offline/online progression.
- **3D Rendering & Spatial Audio**: ACES filmic tone mapping, bloom, screen-space ambient occlusion (SSAO), FXAA/CAS, two-cascade shadows, HDRI skybox reflections, GPU particle VFX, crisply scaled Dear ImGui `Rajdhani` UI, and `miniaudio` 3D positional audio.

---

## Repository Layout

```text
├── CMakeLists.txt               # Top-level CMake project (IronlineOps)
├── CMakePresets.json            # Presets: Windows, Linux Client/Server, WebAssembly, Android
├── vcpkg.json                   # C++ manifest dependencies with platform filters
├── assets/                      # Maps, glTF/GLB models, ozz animations, textures, shaders, WAV audio, JSON configs
├── cmake/                       # Offline bgfx shaderc cross-compilation modules
├── docs/                        # ARCHITECTURE.md, BUILD.md, DEPENDENCIES.md, MECHANICS.md, ROADMAP.md
├── game/
│   ├── engine/                  # core, ecs, physics, animation, assets, scene, renderer, audio, input, networking
│   ├── gameplay/                # player, weapons, combat, ai, game_modes, progression
│   ├── app/                     # Cross-platform SDL3 application client
│   ├── servers/dedicated_server/# Headless authoritative ENet game server
│   ├── platforms/               # Platform icons, manifests, shells & Gradle scaffold (windows, linux, web, android)
│   └── backend/                 # NestJS TypeScript API (auth, matchmaking, profiles, stats)
├── infrastructure/docker/       # Postgres 16 + Valkey 8 + Backend Docker Compose setup
├── tests/                       # Catch2 unit, integration, networking soak & combat suites
└── tools/                       # Platform build scripts, asset pipelines & map validators
```

---

## Quick Start (All Platforms)

> Install **Git**, **Git LFS** (`git lfs install && git lfs pull`), **CMake 3.25+**, **Ninja**, **vcpkg** (`VCPKG_ROOT`), **Python 3.10+**, and **Node.js 22+**.

### Validate Assets & Run Full Check
```powershell
# Windows (adds -IncludeAndroid to also build & debug-sign Android APK)
.\tools\verify_all.ps1 -Package
```
```bash
# Linux
./tools/verify_all.sh --package
```

### Build Per Platform
- **Windows (`x64`, MSVC)**:
  ```powershell
  .\tools\build_win.ps1 -Preset windows-x64-release -Reconfigure -RunTests -SmokeTest -Package
  ```
- **Linux (`x64`, Client + Server or Dedicated Server Only)**:
  ```bash
  ./tools/build_linux.sh --preset linux-x64-release --reconfigure --run-tests --smoke-test --package
  # Headless server only:
  ./tools/build_linux.sh --server-only --reconfigure --run-tests --smoke-test --package
  ```
- **WebAssembly (`wasm32-emscripten`, requires `EMSDK` 3.1.64+)**:
  ```powershell
  .\tools\build_web.ps1 -Reconfigure -Package -Serve
  # Open http://127.0.0.1:8770/fps_client.html
  ```
  ```bash
  ./tools/build_web.sh --reconfigure --package --serve
  ```
- **Android (`arm64-v8a` APK / AAB, requires JDK 17 + Android SDK 34 + NDK `26.3.11579264`)**:
  ```powershell
  # Local debug-signed install onto a USB ADB device:
  .\tools\build_android.ps1 -Format apk -DebugSign -Package -Install
  ```
  ```bash
  # Release APK + AAB (with release keystore env vars or --debug-sign fallback):
  ./tools/build_android.sh --format both --debug-sign --package
  ```
- **Backend API & Local Postgres/Valkey Stack**:
  ```bash
  docker compose -f infrastructure/docker/docker-compose.yml up --build
  # Or standalone build + unit/soak tests:
  ./tools/build_backend.sh --run-tests --package
  ```

For full toolchain setup details, see [docs/BUILD.md](docs/BUILD.md).

---

## CI/CD, Signing & Releases

Two GitHub Actions workflows handle continuous integration and automated multi-platform releases:

- **[`.github/workflows/ci.yml`](.github/workflows/ci.yml)**: Runs on pushes/PRs to `main` and `master`. Validates maps/assets/shell scripts, runs live Postgres + Valkey backend unit/soak tests, builds/tests Windows & Linux binaries with smoke tests, compiles and validates the WebAssembly bundle, and builds/signs/verifies Android `.apk` & `.aab` artifacts.
- **[`.github/workflows/release.yml`](.github/workflows/release.yml)**: Triggers on version tags (`v*.*.*`) or manual dispatch. Runs validation gates, builds & signs all platform packages (Windows, Linux client + dedicated server, WebAssembly, Android APK + AAB, NestJS backend), computes `SHA256SUMS.txt`, and publishes a GitHub Release.

### Optional Repository Secrets for Production Signing
Configure these secrets under **Settings -> Secrets and variables -> Actions** to sign release artifacts (when omitted, Android uses an ephemeral debug keystore clearly suffixed `-debugsigned` and Windows skips Authenticode signing):
- `ANDROID_KEYSTORE_BASE64`: Base64-encoded `.jks` / `.keystore` signing file.
- `ANDROID_KEYSTORE_PASSWORD`: Keystore password.
- `ANDROID_KEY_ALIAS`: Signing key alias.
- `ANDROID_KEY_PASSWORD`: Signing key password.
- `WINDOWS_CERT_PFX_BASE64` / `WINDOWS_CERT_PFX_PASSWORD`: Optional Authenticode code-signing PFX certificate and password.

---

## Controls (Desktop Default)

| Action | Input |
|---|---|
| Move / Look | `W A S D` / Mouse |
| Fire / Aim Down Sights | `LMB` / `RMB` |
| Sprint / Crouch / Prone | `Shift` / `C` or `Ctrl` / `Z` |
| Jump / Vault | `Space` |
| Lean Left / Right | `Q` / `E` |
| Reload / Melee / Operator Ability | `R` / `F` / `K` |
| Weapon Slots / Throwables / Drop Bomb | `1-4` / `G` / `X` |
| Switch FPS / TPS Camera | `V` |
| Scoreboard / Pause Menu | `Tab` / `Esc` |

---

## License

Released under the [MIT License](LICENSE).
