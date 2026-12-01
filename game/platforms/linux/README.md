# Linux Platform Target (`x64-linux`)

- Builds both the SDL3 + bgfx (`Vulkan` / `OpenGL`) client (`fps_client`) and headless authoritative dedicated server (`fps_dedicated_server`) via CMake presets `linux-x64-release` and `linux-server-release`.
- Automated script: `./tools/build_linux.sh --preset linux-x64-release --run-tests --package` (or `--preset linux-server-release` for server-only headless hosts).
- Includes desktop launcher entry `ironline-ops.desktop` and icon `ironline-ops.png`.
