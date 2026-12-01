# Third-Party Notices & Attributions

Ironline Ops is released under the permissive **MIT License** ([LICENSE](LICENSE)). The project builds upon the following open-source libraries and CC0 game assets, each used under its respective permissive license:

## C++ Engine, Runtime & Android Glue
- **SDL3** (`3.4.8`, `Zlib`) — Cross-platform windowing, input, audio device, VFS, and `org.libsdl.app` Android Java glue (`game/platforms/android/app/src/main/java/org/libsdl/app/`).
- **bgfx / bx / bimg** (`1.129.8940-496`, `BSD-2-Clause`) — Cross-platform rendering abstraction (Direct3D 11/12, Vulkan, OpenGL/GLES3, WebGL2) and offline `shaderc` compiler.
- **Jolt Physics** (`5.5.0`, `MIT`) — Rigid body simulation, raycasts, and virtual character collision.
- **ozz-animation** (`0.17.0`, `MIT`) — Runtime skeletal animation sampling and layer blending.
- **Recast & Detour** (`1.6.0`, `Zlib`) — Navigation mesh generation and AI pathfinding.
- **EnTT** (`3.16.0`, `MIT`) — Entity Component System registry.
- **miniaudio** (`0.11.25`, `Unlicense OR MIT-0`) — Cross-platform 3D spatial audio mixer.
- **Dear ImGui** (`1.92.8`, `MIT`) — HUD, tactical menus, and inspection overlay.
- **cgltf** (`1.15`, `MIT`) & **stb** (`MIT OR Unlicense`) — glTF 2.0 / GLB mesh and image decoding.
- **ENet** (`1.3.18`, `MIT`) — Reliable/unreliable UDP game networking on native targets.
- **glm** (`1.0.3`, `MIT`), **nlohmann/json** (`3.12.0`, `MIT`), **spdlog** (`1.17.0`, `MIT`), **fmt** (`12.1.0`, `MIT`).
- **Catch2** (`3.15.0`, `BSL-1.0`) — Unit and integration test harness.

## Backend & Assets
- **NestJS**, **pg**, **ioredis**, **TypeScript** — MIT / BSD permissive dependencies under `game/backend/`.
- **Bundled Fonts, Models, Textures, HDRIs & SFX** (`assets/`) — Authored procedurally for this repository or sourced from CC0 (public domain) packs (Kenney CC0 / Poly Haven CC0 / Mixamo runtime bakes).
