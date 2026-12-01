# WebAssembly Platform Target (`wasm32-emscripten`)

- **Core Runtime**: SDL3 (`SDL_MAIN_USE_CALLBACKS`), `bgfx` (`OpenGLES` / WebGL 2 single-threaded mode), `JPH::JobSystemSingleThreaded`, sequential `AssetLibrary` glTF decoding, `--preload-file assets@/assets`, and loading progress overlay in [`index.html`](index.html).
- **Multiplayer Bridge**: Backed by [`net_transport.js`](net_transport.js), supporting **WebTransport** datagrams (`https://`), **WebSocket** (`ws://` / `wss://`), and custom **WebRTC DataChannel** adapters via `window.fpsCreateNetAdapter`.
- **Automated Build & Serve**: Use [`tools/build_web.ps1`](../../../tools/build_web.ps1) or [`tools/build_web.sh`](../../../tools/build_web.sh) with `--package` / `--serve`.
