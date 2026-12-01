# Cross-Platform 3D FPS/TPS Engine & Game Architecture

## 1. Architectural Principles

This project is built as a modular, code-first C++20 game framework and shooter game targeting **Windows**, **Android**, and **WebAssembly (WebGL2/WebGPU)** from a single shared gameplay core, paired with an authoritative **Linux/Windows Dedicated Server** and a **TypeScript/NestJS Backend** for persistent meta-services.

Core invariants:
1. **Simulation / Rendering Separation**: Gameplay, physics, AI, and networking run on a deterministic fixed-timestep simulation (`60 Hz` default client/local tick; configurable `60/128 Hz` server tick). Rendering runs at display refresh rate, interpolating visual transforms between the previous and current simulation states.
2. **Perspective-Agnostic Character Core**: Movement, collision, ground/slope detection, vaulting, and hitboxes live in the gameplay/physics simulation (`gameplay/player`) and never depend on animation frame timing or FPS vs. TPS camera mode. FPS arms and TPS full-body rigs are purely presentation views attached to the same player entity.
3. **Unified Authority Abstraction (`IGameAuthority`)**:
   - **Local Authority** (Offline / Bot Matches / Training): Runs the simulation, AI bots, damage resolution, and match rules locally in-process. Progression is stored in an untrusted local profile.
   - **Remote Server Authority** (Online Multiplayer): Runs the exact same simulation rules on the dedicated server. Clients send timestamped input commands, perform client-side prediction & reconciliation on their local player, interpolate remote entities, and accept server-authoritative damage, ammo, inventory, and match outcomes.
4. **Data-Driven Configuration**: Weapons, attachments, characters, maps, spawns, and game modes are defined in versioned JSON/binary assets—never hardcoded in C++.
5. **Platform Isolation**: OS windowing, native surface handles, touch/gyro sensors, filesystem/asset I/O, and network transports sit behind narrow interfaces in `engine/platform` and `engine/networking`, keeping `engine/core`, `engine/ecs`, and `gameplay/*` 100% platform-neutral.

---

## 2. Layered Module Architecture

```text
+-----------------------------------------------------------------------+
|                         Application / Client                          |
|   Platforms: Windows (Win32) | Android (NDK/Gradle) | Web (Wasm)      |
+-----------------------------------+-----------------------------------+
                                    |
        +---------------------------+---------------------------+
        |                                                       |
        v                                                       v
+-------+-------------------+                       +-----------+-------+
|    Presentation Layer     |                       |   UI & Tooling    |
| - engine/renderer (bgfx)  |                       | - HUD / Menus     |
| - engine/animation (ozz)  |                       | - Dear ImGui      |
| - engine/audio (miniaudio)|                       | - Tracy (native)  |
+-------+-------------------+                       +-----------+-------+
        ^                                                       ^
        | reads snapshots / events                              | input cmds
+-------+-------------------------------------------------------+-------+
|                        Shared Gameplay Core                           |
| - gameplay/player (FPS/TPS controllers, camera logic)                 |
| - gameplay/weapons (data-driven ballistics, recoil, attachments)      |
| - gameplay/combat (damage, hitboxes, armor, kill feed)                |
| - gameplay/ai (Recast/Detour navmesh, behavior trees, perception)     |
| - gameplay/game_modes (TDM, FFA, Domination, S&D, CTF, Gun Game)      |
| - gameplay/progression (local offline / server-validated online)      |
+-----------------------------------+-----------------------------------+
                                    |
+-----------------------------------+-----------------------------------+
|                         Engine Simulation Core                        |
| - engine/core (app lifecycle, fixed-step loop, logging, config, VFS)  |
| - engine/ecs (EnTT registry wrapper, serialization, system scheduler) |
| - engine/physics (Jolt Physics world, layers, raycasts, character)    |
| - engine/scene (world/level graph, GLB & map loader, culling)         |
| - engine/assets (async resource cache, KTX2/GLB/ozz handles)          |
| - engine/input (unified action mapping: KBM, gamepad, touch, gyro)    |
| - engine/networking (INetworkTransport, snapshots, prediction, lag)   |
+-----------------------------------+-----------------------------------+
                                    |
        +---------------------------+---------------------------+
        |                                                       |
        v                                                       v
+-------+-------------------+                       +-----------+-------+
|  Dedicated Game Server    |                       | Backend Services  |
| - Headless C++20 binary   |                       | - NestJS (TS)     |
| - No renderer / audio     | <--- HTTPS/gRPC ----> | - PostgreSQL      |
| - Authoritative tick      |                       | - Redis           |
| - Lag compensation rewind |                       | - S3/CDN Assets   |
+---------------------------+                       +-------------------+
```

---

## 3. Repository Directory Structure

```text
3d-multiplayer-fps/
├── CMakeLists.txt                  # Top-level CMake project & presets integration
├── CMakePresets.json               # Windows, Android, Linux Server, Emscripten presets
├── vcpkg.json                      # Dependency manifest (with pinned builtin-baseline)
├── vcpkg-configuration.json        # Registry configuration
├── .gitignore
├── .gitattributes                  # Git LFS rules for binary game assets
├── docs/
│   ├── ARCHITECTURE.md             # This architecture specification
│   ├── DEPENDENCIES.md             # Exact versions, licenses, platform matrix
│   ├── ROADMAP.md                  # Milestone 1–7 plan & exit criteria
│   ├── PROGRESS.md                 # Live status of tasks & blockers
│   └── BUILD.md                    # Platform-by-platform build instructions
├── game/
│   ├── engine/
│   │   ├── core/                   # App, Log, Time, Config, EventBus, VFS, Platform types
│   │   ├── ecs/                    # EnTT registry, core Transform/Hierarchy components
│   │   ├── renderer/               # bgfx context, shaders, PBR/lit pipeline, Camera, Mesh
│   │   ├── assets/                 # AssetManager, GLB/glTF loader (cgltf), KTX2 loader
│   │   ├── scene/                  # Scene graph, level/map JSON loader, culling
│   │   ├── input/                  # InputActionMap (KBM, Gamepad, Touch, Gyro)
│   │   ├── physics/                # Jolt Physics wrapper (Milestone 2+)
│   │   ├── animation/              # ozz-animation wrapper & state machine (Milestone 2+)
│   │   ├── audio/                  # miniaudio 3D spatial mixer (Milestone 5+)
│   │   └── networking/             # INetworkTransport, ENet/GNS/WebRTC adapters (Milestone 4+)
│   ├── gameplay/
│   │   ├── player/                 # FPS/TPS character controller & camera rig
│   │   ├── weapons/                # Weapon framework, ballistics, recoil, attachments
│   │   ├── combat/                 # Health, armor, hitboxes, damage, kill feed
│   │   ├── ai/                     # Behavior trees, perception, Recast navigation
│   │   ├── game_modes/             # IGameMode + TDM, FFA, Domination, S&D, CTF, Gun Game
│   │   └── progression/            # XP, unlocks, challenges, local/remote stores
│   ├── app/                        # Client application entry point (SDL3 callbacks / main)
│   ├── platforms/
│   │   ├── windows/                # Win32 platform hooks & manifest
│   │   ├── android/                # Gradle + AndroidManifest + GameActivity/SDL3 bridge
│   │   └── web/                    # Emscripten HTML shell, WebGL2/WebGPU canvas glue
│   ├── servers/
│   │   └── dedicated_server/       # Headless authoritative server executable (Milestone 4+)
│   └── backend/                    # NestJS services (auth, matchmaking, profiles, stats)
├── assets/
│   ├── shaders/                    # bgfx .sc shader sources + compiled platform bins
│   ├── models/                     # GLB/glTF 3D models (including procedural/test assets)
│   ├── characters/
│   ├── weapons/
│   ├── maps/
│   ├── textures/
│   ├── animations/
│   ├── audio/
│   └── config/                     # Data-driven JSON configs (weapons, modes, quality)
├── tools/
│   ├── asset_pipeline/             # Shader/texture/mesh offline compilation scripts
│   ├── map_tools/
│   └── debugging/
├── tests/
│   ├── unit/
│   ├── integration/
│   ├── networking/
│   └── performance/
└── infrastructure/
    ├── docker/
    ├── terraform/
    └── deployment/
```

---

## 4. Key Subsystem Designs

### 4.1 Windowing & Graphics Backend Integration (SDL3 + bgfx)
- **Window Lifecycle**: Uses SDL3 (`SDL_MAIN_USE_CALLBACKS` compatible structure or unified loop via `App::Run` / Emscripten `emscripten_set_main_loop_arg`) so Windows, Android (`ANativeWindow`), and Emscripten (`#canvas`) share a single event & frame pump.
- **Native Handle Extraction**: Uses SDL3's `SDL_GetWindowProperties`:
  - Windows: `SDL_PROP_WINDOW_WIN32_HWND_POINTER` -> `bgfx::PlatformData::nwh` (Direct3D 11 default, D3D12/Vulkan selectable).
  - Android: `SDL_PROP_WINDOW_ANDROID_WINDOW_POINTER` -> `bgfx::PlatformData::nwh` (Vulkan primary on API 28+, OpenGL ES 3.1+ fallback).
  - WebAssembly: `"#canvas"` -> `bgfx::PlatformData::nwh` (WebGL 2 primary; single-threaded bgfx render mode).
  - Linux: `SDL_PROP_WINDOW_X11_WINDOW_NUMBER` / `SDL_PROP_WINDOW_WAYLAND_SURFACE_POINTER`.
- **Shader Pipeline**: Shaders are authored once in bgfx `.sc` syntax (`varying.def.sc`, `vs_*.sc`, `fs_*.sc`) and compiled offline via `shaderc` (`bgfx[tools]`) into target profiles:
  - `dx11` (Windows D3D11/D3D12)
  - `spirv` (Vulkan on Windows/Android/Linux)
  - `essl` (Android OpenGL ES / WebGL 2)
- **Quality Presets (`Low`, `Medium`, `High`, `Ultra`)**: Stored in `assets/config/graphics_presets.json`, controlling shadow resolution/cascades, AO, bloom, MSAA/FXAA, render scale, LOD bias, and max dynamic lights.

### 4.2 Physics & Character Controller (Milestone 2+)
- **Jolt Physics** provides swept-shape (`JPH::CharacterVirtual`) movement, rigid bodies, collision layers (`StaticWorld`, `DynamicProp`, `PlayerHitbox`, `Projectile`, `Trigger`), and simplified collider primitives.
- Character movement state machine (walk, sprint, crouch, slide, jump, fall, vault/climb, stamina) runs deterministically inside fixed-step updates, cleanly separated from `ozz-animation` visual state machines.

### 4.3 Networking & Authority Split (Milestone 4+)
- `INetworkTransport` abstracts reliable/unreliable message channels:
  - **Native Clients & Dedicated Server**: `ENet` (UDP with reliable/unreliable channels, low overhead, clean Windows/Linux/Android support) or `GameNetworkingSockets` (shared library on native targets).
  - **WebAssembly Clients**: Browser **WebRTC DataChannels** (unordered/unreliable + ordered/reliable) or **WebTransport**, bridged via `libdatachannel` / WebTransport gateway on the server edge.
- **Server-Authoritative Flow**:
  - Client samples inputs -> assigns `tick` & `sequence_id` -> predicts local movement -> sends `InputCmd` packet.
  - Server validates movement speed/bounds, fire rate, ammo, and rewinds world hitboxes using `lag_ms` history for server-side hit validation -> broadcasts delta-compressed `WorldSnapshot`.
  - Client reconciles mispredictions and interpolates remote actors with a configurable jitter buffer (~2–3 ticks).
