# Windows Platform Target (`x64-windows`)

- Primary development target built via MSVC (VS 2022/2026 BuildTools), Ninja, CMake, and `vcpkg`.
- Default graphics backend: Direct3D 11 (`d3d11`), with `d3d12`, `vulkan`, and `opengl` selectable via config, plus full Win32 app icon (`app.ico`) and version metadata (`app.rc`).
- Automated build, CTest, smoke checks, Authenticode signing, and zip packaging: [`tools/build_win.ps1`](../../../tools/build_win.ps1).
