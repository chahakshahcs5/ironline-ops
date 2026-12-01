# Project Progress Tracker

Last updated: 2026-11-25

## Completed
- [x] Workspace inspection & host toolchain audit (Windows 11 x64, MSVC `14.51.36231`, CMake `4.4.2`, Ninja `1.13.2`, VS-bundled `vcpkg`, Git `2.55.0`, Git LFS `3.7.1`, WSL2 `Ubuntu`, Podman, Node `v24.18.0`, Python `3.14.7`, ADB).
- [x] Dependency version, license, and cross-platform compatibility audit against `vcpkg` baseline `e03dc9b29710050cd1018bc5674688108658d327`.
- [x] Repository initialization (`git init`, `.gitignore`, `.gitattributes` for Git LFS).
- [x] Architecture & Feasibility documentation ([ARCHITECTURE.md](ARCHITECTURE.md), [DEPENDENCIES.md](DEPENDENCIES.md), [ROADMAP.md](ROADMAP.md), [BUILD.md](BUILD.md)).
- [x] **Milestone 1: Engine Foundation** — Built and verified on Windows x64:
  - `CMakeLists.txt`, `CMakePresets.json`, `vcpkg.json`, `cmake/CompileShaders.cmake`, `tools/build_win.ps1`.
  - `engine/core` (`Log`, `FrameTimer`, `Vfs` via SDL3 `SDL_LoadFile`, `ConfigLoader`, `Telemetry`).
  - `engine/input` (`InputState` for keyboard, mouse, touch drag).
  - `engine/assets` (`GltfLoader` using `cgltf` + `stb_image`, procedural `.glb` asset generators).
  - `engine/renderer` (SDL3 + bgfx `Direct3D 11`/`Vulkan`/`GLES3`/`WebGL2` handle extraction, offline `shaderc` `dx11`+`spirv` compilation, `Camera`, `GpuModel`, `Renderer`, `ImGuiOverlay`).
- [x] **Milestone 2: Gameplay Foundation** — Built and verified on Windows x64:
  - `engine/ecs` (`EnTT 3.16.0` `World`, `SimulationClock`, `TransformComponent` interpolation).
  - `engine/physics` (`Jolt Physics 5.5.0` `PhysicsWorld`, collision layers, static mesh colliders, raycasts, `CharacterBody`).
  - `engine/animation` (`ozz-animation 0.17.0` runtime linkage + `AnimationStateMachine` locomotion/upper-body layering).
  - `engine/input` (`InputActionMapper` producing `PlayerInputCmd` from KBM/gamepad/gyro/touch).
  - `gameplay/player` (`CharacterController`, `PlayerCameraRig` FPS/TPS toggle, ADS, recoil, shake, TPS wall collision).
  - `gameplay/weapons` (`WeaponDatabase`, `WeaponInstance`).
- [x] **Milestone 3: Offline Game** — Built and verified on Windows x64:
  - `engine/scene` (`MapConfig`), `assets/models/training_compound.glb` + `assets/maps/training_compound.json`.
  - `gameplay/combat` (`CombatSystem`, armor absorption, hitzone multipliers, kill feed).
  - `gameplay/ai` (`NavMesh` via Recast/Detour `1.6.0`, `BehaviorTree`, `BotBrain` 4 difficulty levels).
  - `gameplay/game_modes` (`IGameAuthority`, `GameModeDatabase`, `LocalMatchSession`).
  - `gameplay/progression` (`LocalProfileStore` save/load marked `trustedCompetitive = false`).
- [x] **Milestone 4: Multiplayer** — Built and verified on Windows x64 + NestJS backend:
  - `engine/networking` (`INetworkTransport`, `ENetTransport`, `NetProtocol` with bounds checks & delta compression, `PredictionReconciler`, `SnapshotInterpolator`).
  - `gameplay/game_modes` (`ServerMatchSession` with lag-compensation rewind, rate limiting, input validation; `RemoteClientAuthority`).
  - `game/servers/dedicated_server` (`fps_dedicated_server.exe` headless binary).
  - `game/backend/` (NestJS TypeScript backend: auth, profiles, matchmaking, inventory, server-authenticated stats; `3/3` tests passing) + `infrastructure/docker/` (`docker-compose.yml`, `init.sql`).
- [x] **Milestone 5: Content and Polish** — Built and verified on Windows x64 (`21/21` Catch2 tests + client/server smoke runs):
  - `engine/audio` (`AudioEngine` via `miniaudio 0.11.25` + 8 procedural `.wav` SFX assets).
  - `engine/renderer` (`GraphicsPresetCatalog` Low/Medium/High/Ultra, `fs_lit.sc` distance fog, ACES filmic tone mapping, bloom boost).
  - `gameplay/weapons` (`AttachmentDatabase` + all 8 weapon categories including LMG, Melee, and Frag Grenade projectile).
  - `gameplay/game_modes` (all 8 game modes: TDM, FFA, Domination, Search & Destroy, Capture the Flag, Gun Game, Practice, Custom) + second map (`urban_courtyard`).
  - `game/app` (tabbed Match Setup, Loadout/Attachments, Graphics & Audio Mixer, Multiplayer & Achievements UI).
- [x] **Milestone 6 (Partial — Code & Windows Verification)** & **Milestone 7 (Scaffolding)**:
  - `engine/input` (`MobileSensorAndTouch` SDL3 gyroscope polling + virtual touch HUD controls).
  - Platform scaffolds: `game/platforms/android/` (Gradle + `SDLActivity` + `AndroidManifest.xml`), `game/platforms/web/` (`index.html`), `.github/workflows/ci.yml`, `engine/core/Telemetry.hpp`.

## Advanced Game Mechanics Pass (2026-11-26)
- Movement: added a third **prone** capsule stance (`CharacterBody::SetProne`, eye height + accuracy bonus), contextual **mantle/vault** over low ledges with headroom checks, **wall-run / wall-jump** with side-wall raycasts and momentum projection, **slide-hop chains** with diminishing returns, and **sprint cancellation** while firing/reloading/cooking grenades. All are data-driven in `assets/config/movement.json`.
- Combat: added **downed / bleed-out / teammate revive** (bots revive too), **suppression** (spread penalty + AI cover reaction), and **melee finishers / takedowns** with behind-target and suppressed-target damage bonuses. Bullet drop already existed in `StepBullets`.
- Match logic: added one-shot **overtime** on tied team matches and a timed **supply-drop dynamic event** at the match midpoint.
- AI: bots now react to suppression by crouching, breaking contact and delaying reacquisition; they also revive downed squadmates.
- Networking: `NetActorState` now replicates prone/downed status flags; `ActorSnapshot` exposes prone/wall-run/mantle/downed/suppression/revive state for HUD and presentation.
- Operators: added data-driven active abilities (Shield Wall, Tactical Dash, Field Medic, Recon Pulse, key `K`) plus revive-speed and suppression-resistance role synergies; added a friendly-fire toggle for local matches; HUD now shows downed/bleed-out, suppression, traversal stance, and ability cooldown.

## Verification (2026-11-26)
- Windows x64 debug build: clean.
- `ctest --preset windows-x64-debug`: 28/28 tests passing.

## Visual / UI Polish Pass (2026-11-26)
- HUD: readability scrims, redesigned vitals/armor and weapon telemetry panels with chamfers, corner brackets, gradients, low-HP pulse, and in-bounds slot/utility rows; kill-feed text is ellipsized so long names never overflow.
- Menus: chamfered title briefing column with amber rail/rule, compact tile cards with explicit font sizes, and custom stat bars with always-readable value labels.
- Preview system: hover-driven preview now renders after the menu pass (no one-frame model/title mismatch); `INSPECT` vs `GAME VIEW` toggle matches the in-game first-person pose; studio three-point lighting, brighter near-black weapon albedo, framing brackets, and live-view tag.
- New 3D previews for Throwables (frag/smoke/flash/thermite) and Gear & Supplies (armor, plate, C4, riot shield, UAV, care package, airstrike).
- Rendering: cinematic cool-shadow/warm-highlight grade in lit + sky shaders; studio preview rig with key/fill/rim lights.
- Text legibility: larger baked fonts, brighter muted text, stronger two-tone text shadows, and controlled per-widget font sizes to eliminate collisions.

- [x] **Gameplay Expansion Phases 1–6 (2026-11-30)**:
  - **Phase 1 — Operator Differentiation**: Unique abilities (`CorrosiveCloud`, `ActiveCloak`, `HoloDecoyDash`, `BreachCharge`) & passives (Hazmat `hazardImmune`, Enforcer `blastResistMult`, Ronin `silentMovement`, Striker `gadgetDamageMult`, Vanguard +20 HP revive bonus).
  - **Phase 2 — Tactical Econ, Wave Archetypes & Modes**: Loss-streak & survivor carryover economy with 3s pre-round freeze, Wave Survival Rusher/Heavy/Marksman/Boss archetypes, plus `infection`, `extraction`, and `one_in_chamber` (16 total modes).
  - **Phase 3 — Arsenal, Fire Modes & Gadgets**: `sniper_crossbow` & `pistol_akimbo` (29 weapons), Auto/Burst/Semi cycling (`.`), stationary Bipod bracing, ground weapon drops (`,`) & `[F]` swaps, `ClaymoreMine`, and `MotionSensor`.
  - **Phase 4 — Dynamic Arenas & Events**: Breachable `BunkerDoor`s & `BreachPanel`s, `JumpPad`s, `Zipline`s, Power Switch `18s` Blackout (lighting + AI vision impact), and map Weather Squalls (`desert_outpost` sandstorm, `arctic_outpost` blizzard, storm elsewhere).
  - **Phase 5 — Tactical AI & Traversal**: 5 bot archetypes (`Balanced`, `Breacher`, `Support`, `Marksman`, `Medic`), cover Armor Plate insertion, offensive & smoke throwables, archetype ability usage, Medic rescues, ladder climbing, and JumpPad navigation.
  - **Phase 6 — Competitive & Meta Loop**: Rolling Play of the Game (POTG) highlight & Theater replay focus, mid-match Dynamic Field Bounties, timed Firing Range drills (`Flick 30s`, `Strafe Tracking 30s`, `Precision 45s`) with persisted personal bests, `Bronze`–`Apex` Ranked Divisions, rotating Daily/Weekly contracts across C++ & NestJS backend, and `NetProtocol v9` parity.

## Blocked / Host Environment Gaps (Requires SDK Installation)
- **Android APK Build & Device Verification (Milestone 6)**: Android SDK, Android NDK, and Gradle are not installed on this host (`ANDROID_HOME` and `ANDROID_NDK_HOME` are unset; only `C:\Android\platform-tools\adb.exe` is present). Compiling and testing the `arm64-v8a` `.apk` cannot run on this machine until Android SDK + NDK + Gradle are installed.
- **WebAssembly Build & Browser Verification (Milestone 6)**: Emscripten SDK (`emsdk`) is not installed on this host (`EMSDK` is unset, `emcc` not found). Compiling `.wasm` and validating browser WebRTC/WebTransport transport cannot run on this machine until `emsdk` is installed.
- **Live PostgreSQL / Redis / Podman Container Soak & Load Testing (Milestone 7)**: Docker Compose manifest and NestJS TypeScript build/unit tests are verified; full container stack load/soak testing against live PostgreSQL/Valkey containers has not been executed yet.
