# Dependency Manifest & Feasibility Audit

All C++ package versions below were verified against the Visual Studio BuildTools bundled `vcpkg` baseline commit **`e03dc9b29710050cd1018bc5674688108658d327`** (or upstream release where not present in vcpkg).

## 1. Host Environment Audit (Verified)

| Tool / SDK | Status on Host | Version / Path | Notes |
|---|---|---|---|
| **OS** | Installed | Windows 11 x64 (Build `10.0.26100`) | Primary dev host |
| **MSVC Toolchain** | Installed | VS 18 BuildTools (`MSVC 14.51.36231`) + Windows SDK `10.0.26100.0` | `vcvars64.bat` available |
| **MinGW-w64** | Installed | GCC `16.2.0` (`x86_64-ucrt-posix-seh`) | Secondary toolchain; MSVC preferred for Windows bgfx/Jolt/vcpkg |
| **CMake / Ninja** | Installed | CMake `4.4.2`, Ninja `1.13.2` | On `PATH` |
| **vcpkg** | Installed | `2026-05-27` (VS BuildTools bundled, manifest mode) | Baseline SHA `e03dc9b29710050cd1018bc5674688108658d327` |
| **Git / Git LFS** | Installed | Git `2.55.0.windows.2`, Git LFS `3.7.1` | Initialized in repo |
| **WSL2 / Podman** | Installed | WSL2 `Ubuntu`, `podman-machine-default` | Ready for Linux server & backend containers |
| **Node.js / Python / Java** | Installed | Node `v24.18.0`, Python `3.14.7`, Java `26.0.2.1` | Ready for asset scripts & NestJS backend |
| **ADB** | Installed | `C:\Android\platform-tools\adb.exe` | Device deployment ready |
| **Android SDK / NDK / Gradle** | **NOT INSTALLED** | `ANDROID_HOME` & `ANDROID_NDK_HOME` unset | Required before building Android APKs (Milestone 6 / Android verification) |
| **Emscripten SDK (`emsdk`)** | **NOT INSTALLED** | `EMSDK` unset, `emcc` not found | Required before building WebAssembly targets |

---

## 2. C++ & Runtime Dependency Table

| Library | Version | License | Role | Windows (x64) | Android (arm64/x64) | WebAssembly (Emscripten) | Integration / Caveats |
|---|---|---|---|---|---|---|---|
| **SDL3** | `3.4.8` | `Zlib AND MIT AND Apache-2.0` | Windowing, input, touch, gyro, events | Yes | Yes | Yes | Uses `SDL_GetWindowProperties` for native window handles; supports Emscripten loop callbacks. |
| **bgfx** | `1.129.8940-496` | `BSD-2-Clause AND CC0-1.0` | Cross-platform rendering (DX11/12, Vulkan, GLES3, WebGL2) | Yes | Yes (Vulkan / GLES3) | Yes (WebGL2; WebGPU experimental) | **Caveat**: `multithreaded` feature unsupported on Emscripten (`!emscripten`); offline `shaderc` (`bgfx[tools]`) must run on host. |
| **EnTT** | `3.16.0` | `MIT` | Entity Component System | Yes | Yes | Yes | Header-only C++20; zero platform restrictions. |
| **Jolt Physics** | `5.5.0` | `MIT` | Rigid body, character virtual, raycasts, ragdolls | Yes | Yes | Yes | Supports `JPH_CROSS_PLATFORM_DETERMINISTIC` and WASM `-msimd128`. |
| **ozz-animation** | `0.17.0` | `MIT` | Runtime skeletal animation & blending | Yes | Yes | Yes | **Not in vcpkg baseline**: integrated via CMake `FetchContent` pinned to tag `0.17.0`. |
| **miniaudio** | `0.11.25` | `Unlicense OR MIT-0` | 3D spatial audio playback & capture | Yes (WASAPI) | Yes (AAudio / OpenSL ES) | Yes (Web Audio) | Web Audio requires user gesture unlock in browser. |
| **Recast Navigation** | `1.6.0` | `Zlib` | Navmesh generation & Detour pathfinding | Yes | Yes | Yes | Pure C++; runs identically on dedicated server & offline client. |
| **cgltf** | `1.15` | `MIT` | glTF 2.0 / GLB mesh & scene parsing | Yes | Yes | Yes | Single-header C99; shared with `bgfx[tools]`. |
| **fastgltf** *(optional M2+)* | `0.9.0` | `MIT` | High-speed C++20 glTF parser | Yes | Yes | Yes | Drop-in upgrade if large map load times warrant SIMD parsing. |
| **libktx (KTX-Software)** | `4.4.2` | `Apache-2.0` | KTX2 + Basis Universal GPU texture transcoding | Yes (`x64`/`arm64`) | Yes (NDK static) | Yes (`libktx_read`) | **Caveat**: vcpkg port marks `supports=arm64 | x64 | !windows`; WASM/Android read-only builds should disable Basis encoding & SSE on ARM (`-DBASISU_SUPPORT_SSE=OFF`). |
| **Dear ImGui** | `1.92.8` | `MIT` | Debug UI, profiler overlays, tools | Yes | Yes | Yes | Uses `imgui_impl_sdl3` + custom `imgui_impl_bgfx`. |
| **Tracy Profiler** | `0.13.1` | `BSD-3-Clause` | Frame/CPU/memory telemetry profiler | Yes (`x64`) | Yes | **NO** | **Incompatible with WASM & Windows ARM**: must remain gated behind `GAME_ENABLE_TRACY=OFF` on WebAssembly. |
| **ENet** | `1.3.18` | `MIT` | Native reliable/unreliable UDP transport | Yes | Yes | **NO** | Preferred lightweight native transport; browsers block raw UDP. |
| **GameNetworkingSockets** | `1.5.1` | `BSD-3-Clause` | Alternative Valve UDP/SDR transport | Yes (DLL only) | Yes | **NO** | **Caveats**: vcpkg forbids static Windows & Windows ARM64; requires OpenSSL/protobuf; no WASM support. |
| **libdatachannel** | `0.24.3` | `MPL-2.0` | Server-side WebRTC DataChannels for Web clients | Yes | Yes | N/A (Browser native) | **License note**: `MPL-2.0` is weak file-level copyleft; keep unmodified or isolate any changes in dedicated files. |
| **glm** | `1.0.3` | `MIT` | Vector/matrix/quaternion math | Yes | Yes | Yes | Header-only. |
| **nlohmann-json** | `3.12.0` | `MIT` | Data-driven weapon/map/mode configs | Yes | Yes | Yes | Header-only. |
| **spdlog** | `1.17.0` | `MIT` | Structured logging (console, file, Android logcat) | Yes | Yes | Yes | Header-only or compiled; configure Android logcat sink on `__ANDROID__`. |
| **Catch2** | `3.15.0` | `BSL-1.0` | C++ unit & integration testing | Yes | Host/Emulator | Node (via Emscripten) | Used for gameplay, physics, and protocol tests. |

---

## 3. Backend & Tooling Dependencies (Milestone 4+)

| Component | Stack / Version | License | Notes |
|---|---|---|---|
| **Backend API** | NestJS (TypeScript), Node `v24.18.0` | MIT | Accounts, auth, parties, matchmaking, stats, leaderboards |
| **Relational DB** | PostgreSQL 16+ | PostgreSQL License | Authoritative player profiles, progression, match history |
| **Cache / Ephemeral State** | Redis 7+ | RSALv2 / SSPLv1 (or Valkey `BSD-3-Clause`) | Prefer **Valkey** (`BSD-3-Clause`) or Redis-compatible API for clean open licensing in production |
| **Asset Storage / CDN** | S3-compatible (MinIO / Cloud S3) + CDN | Apache-2.0 / Managed | GLB, KTX2, `.ozz`, audio bundles & patches |
| **GPU Debugging** | RenderDoc | MIT | Frame capture on Windows (D3D11/Vulkan) & Android |
| **3D Asset Authoring** | Blender | GPL-3.0 (tool only; exported assets owned by project) | Primary map, weapon, and character authoring via GLB export |

---

## 4. Summary of Incompatible / Experimental Integrations & Mitigations

1. **GameNetworkingSockets / ENet on WebAssembly**: Browsers forbid raw UDP sockets.
   - *Mitigation*: `INetworkTransport` isolates transport; native targets use `ENet` (or `GameNetworkingSockets`), WebAssembly targets use Emscripten WebRTC DataChannels / WebTransport talking to a server WebRTC/WebTransport edge adapter.
2. **bgfx Multithreaded Renderer on WebAssembly**: Emscripten single-threaded WebGL2 contexts cannot run bgfx's split render thread without SharedArrayBuffer/COOP-COEP constraints.
   - *Mitigation*: `bgfx` vcpkg port automatically disables `multithreaded` on `emscripten`; renderer initialization configures single-threaded mode when `__EMSCRIPTEN__` is defined.
3. **bgfx WebGPU Backend on WebAssembly**: Experimental (`Emdawnwebgpu`); browser support and bgfx SPIRV-to-WGSL pipeline are still evolving.
   - *Mitigation*: Default WebAssembly target to **WebGL 2 (`essl`)** for maximum stability and compatibility; evaluate WebGPU as an opt-in backend in Milestone 6.
4. **Tracy Profiler on WebAssembly**: Incompatible (OS threads/TCP sockets).
   - *Mitigation*: Gate behind `GAME_ENABLE_TRACY` CMake option (OFF on Emscripten).
5. **ozz-animation Missing from vcpkg Baseline**: Not present in `e03dc9b29710050cd1018bc5674688108658d327`.
   - *Mitigation*: Fetch via CMake `FetchContent` pinned to `v0.17.0` in Milestone 2.
6. **libktx vcpkg Windows x86 / Emscripten Constraints**: `ktx` port restricts `supports=arm64 | x64 | !windows`.
   - *Mitigation*: Target 64-bit on Windows (`x64-windows`) and configure `libktx_read` statically for Android/Emscripten in Milestone 5/6; Milestone 1 uses `cgltf` + `stb_image` (bundled with bgfx/stb) for immediate GLB texture/mesh loading.
