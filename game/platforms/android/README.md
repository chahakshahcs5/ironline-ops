# Android Platform Target (`arm64-v8a`)

- **Application ID**: `com.ironlineops.game` (`Ironline Ops`, minSdk `28`, targetSdk/compileSdk `34`).
- **Graphics & Audio**: OpenGL ES 3.0+ (`essl` shaders packaged under `assets/shaders/compiled/essl`), VFS-backed `Rajdhani` memory font loading, and `miniaudio` AAudio with APK asset decoding fallback.
- **Native Integration**: CMake preset `android-arm64-release` links `SDL3::SDL3` statically into `libmain.so`; `FpsActivity` loads `"main"`.
- **Automated Build & Signing**: Use [`tools/build_android.ps1`](../../../tools/build_android.ps1) or [`tools/build_android.sh`](../../../tools/build_android.sh) to build APK/AAB outputs, verify `apksigner` signatures, and deploy via `adb`.
