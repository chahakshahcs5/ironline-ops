# Milestone-Based Implementation Plan

Development proceeds strictly one milestone at a time. No subsequent milestone begins until the current milestone builds cleanly, runs, and satisfies all exit criteria.

---

## Milestone 1: Engine Foundation *(Current)*
**Goal**: Working cross-platform-structured C++20 engine executable that opens a window, initializes bgfx, compiles/loads shaders, loads a 3D GLB model, and renders it with basic directional lighting and a movable camera.

**Deliverables**:
- Repository initialized (`git`, Git LFS, directory layout, engineering docs).
- `vcpkg.json` manifest + `CMakeLists.txt` + `CMakePresets.json`.
- `engine/core`: Application lifecycle, fixed/variable frame timer, `spdlog` logger, `Config`, platform abstractions.
- `engine/input`: Keyboard/mouse input abstraction (with touch/gamepad hooks ready).
- `engine/renderer`: SDL3 window + bgfx initialization (`D3D11`/`Vulkan`/`GLES`/`WebGL2` selection), offline `shaderc` shader build step, basic lit Blinn-Phong/PBR-ready shader, `Camera` (free-fly / orbit movable camera), `Mesh` & `Texture` resources.
- `engine/assets`: `cgltf`-based `.glb` / `.gltf` 3D model loader (positions, normals, UVs, base color textures, material factors, node transforms).
- Sample procedural/bundled `.glb` asset (`assets/models/test_crate.glb` or `target_range_prop.glb`) loaded at startup and rendered in 3D with interactive WASD + mouse look camera and Dear ImGui debug stats overlay.

**Exit Criteria**:
- Builds cleanly on Windows (`x64-windows` via MSVC + Ninja + vcpkg).
- Launches, initializes bgfx, loads the `.glb` asset, renders lit 3D geometry with depth buffering and movable camera, and exits cleanly with zero memory leaks/crashes.

---

## Milestone 2: Gameplay Foundation
**Goal**: ECS world, Jolt Physics simulation, responsive FPS/TPS character controller, perspective camera switching, basic `ozz-animation` integration, and data-driven weapon framework.
- EnTT registry & simulation loop (`60 Hz` fixed tick + render interpolation).
- Jolt Physics integration (`CharacterVirtual`, collision layers, raycasts, trigger volumes).
- Perspective-independent character controller (walk, sprint, crouch, slide, jump, slope handling, stamina).
- FPS & TPS camera modes with collision, smoothing, ADS zoom, FOV, and recoil impulses.
- Unified `InputActionMap` (KBM, controller, touch/gyro interface).
- `ozz-animation` (`0.17.0`) skeletal playback & upper/lower body layering.
- Data-driven weapon framework (`weapons.json`), raycast/projectile firing, reload, spread, recoil, hit markers.
- Unit tests (`Catch2`) for movement invariants, weapon state machine, and config loading.

---

## Milestone 3: Offline Game
**Goal**: Complete single-player / offline bot match playable end-to-end without network connectivity.
- Data-driven map format (`.glb` visual geometry + simplified physics colliders + spawn/objective markers).
- Recast/Detour navmesh + AI bots (behavior tree, vision cones, hearing, cover, flanking, 4 difficulty tiers).
- `IGameAuthority` local implementation.
- Combat system (health, armor, body-part multipliers, damage falloff, kill feed).
- Initial game modes (`Team Deathmatch`, `Free For All`, `Practice / Training`).
- In-game HUD & pause/match-summary/offline-loadout UI.
- Local save/load profile & settings persistence.

---

## Milestone 4: Multiplayer
**Goal**: Dedicated authoritative server and synchronized online multiplayer.
- Headless `dedicated_server` binary running shared gameplay + physics + AI simulation.
- `INetworkTransport` with `ENet` (native) and WebRTC/WebTransport adapter design.
- Fixed-tick snapshots, delta compression, client-side prediction, server reconciliation, entity interpolation.
- Server-side lag compensation (hitbox rewind) & anti-cheat validation (movement, fire-rate, ammo, rate limits).
- Connection recovery / reconnection / latency & packet-loss metrics.
- NestJS backend services (Auth, Accounts, Matchmaking, Parties/Friends, Leaderboards, PostgreSQL + Redis/Valkey).
- Automated networking & protocol unit/integration tests.

---

## Milestone 5: Content and Polish
**Goal**: Production-grade game feel, graphics scalability, audio, and full game mode suite.
- Complete PBR pipeline (CSM shadows, SSAO, bloom, ACES tone mapping, HDR, IBL/reflections, fog, GPU instancing, frustum/occlusion culling, LOD, dynamic resolution, anti-aliasing).
- Scalable graphics presets (`Low`, `Medium`, `High`, `Ultra`).
- Full weapon arsenal (AR, SMG, Sniper, Shotgun, Pistol, LMG, Melee, Grenades/Explosives) + attachments.
- Remaining game modes (`Domination`, `Search and Destroy`, `Capture the Flag`, `Gun Game`, `Custom Match`).
- `miniaudio` 3D spatial audio, occlusion, weapon/footstep/UI/VO mixes.
- Advanced animation (IK hands/feet, ragdolls, hit reactions, aim offsets).
- Full menu flow (Main Menu, Lobby, Loadout, Profile, Stats, Settings).
- Progression system (XP, unlocks, challenges, achievements, rank).

---

## Milestone 6: Cross-Platform
**Goal**: Full verified builds and tuned UX/performance across Windows, Android, and WebAssembly.
- **Android**: Gradle/NDK build (`arm64-v8a`), touch HUD customization, virtual joysticks, gyroscope aiming, Vulkan/GLES3 fallback, adaptive thermal/graphics scaling, `adb` device testing (requires Android SDK/NDK installation).
- **WebAssembly**: Emscripten build (`wasm32-emscripten`), WebGL2 renderer path, Web Audio gesture unlock, WebRTC/WebTransport client networking (requires `emsdk` installation).
- Cross-platform performance profiling (Tracy on native, browser DevTools on Web) meeting target frame rates (60+ FPS desktop, 30–60 FPS mid/high Android).

---

## Milestone 7: Production Readiness
**Goal**: CI/CD, observability, hardening, and deployment.
- Comprehensive unit, integration, networking, and soak/load test suites.
- Crash reporting & telemetry pipeline.
- Docker/Podman & Terraform deployment manifests for dedicated servers and NestJS backend.
- Asset patching / CDN pipeline (KTX2 + GLB + `.ozz` bundles).
- Server anti-cheat audit logs & security review.
