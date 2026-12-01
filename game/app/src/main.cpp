#define SDL_MAIN_USE_CALLBACKS 1
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>

#include "GameSession.hpp"
#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/FrameTimer.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Telemetry.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/input/InputState.hpp"
#include "engine/renderer/Renderer.hpp"
#include "gameplay/progression/LocalProfile.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <memory>
#include <string>

#ifdef __EMSCRIPTEN__
#include <emscripten.h>
#endif

#ifdef _WIN32
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace {

struct AppContext {
    SDL_Window* window = nullptr;
    engine::core::EngineConfig config;
    engine::core::FrameTimer timer;
    engine::input::InputState input;
    engine::renderer::Renderer renderer;
    game::GameSession session;
    uint64_t smokeTestFrames = 0;
    std::string screenshotPath;
    bool titleSmoke = false;
    bool fireSmoke = false;
    bool fpsSmoke = false;
    bool tpsSmoke = false;
    bool adsSmoke = false;
    bool buySmoke = false;
    bool gunsmithSmoke = false;
    bool throwablesSmoke = false;
    bool operatorsSmoke = false;
    bool gearSmoke = false;
    bool gameViewSmoke = false;
    bool arsenalSmoke = false;
    bool setupSmoke = false;
    bool windowedFlag = false;
    bool isFullscreen = false;
    bool launchModeApplied = false;
    uint32_t splashFramesShown = 0;
    std::string weaponOverride;
    std::string backendUrlOverride;
    engine::core::TelemetryTracker telemetry;
    engine::core::TelemetryReporter telemetryReporter;
    std::string telemetryDir;
};

void ApplyBorderlessFullscreen(SDL_Window* window, bool enable) {
    if (!window) return;
    if (enable) {
        SDL_SetWindowBordered(window, false);
        SDL_SetWindowFullscreenMode(window, nullptr);
        SDL_SetWindowFullscreen(window, true);
    } else {
        SDL_SetWindowFullscreen(window, false);
        SDL_SetWindowBordered(window, true);
        SDL_SetWindowSize(window, 1280, 720);
        SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);
    }
}

void ApplyLaunchMode(AppContext* ctx) {
    if (!ctx || ctx->launchModeApplied) return;
    ctx->launchModeApplied = true;
    if (!ctx->weaponOverride.empty()) {
        ctx->session.ForceWeapon(ctx->weaponOverride);
    }
    if (ctx->fpsSmoke || ctx->adsSmoke) {
        ctx->session.ForceFirstPerson();
        ctx->input.SetMouseCaptured(ctx->window, true);
    } else if (ctx->tpsSmoke) {
        ctx->session.ForceThirdPerson();
        ctx->input.SetMouseCaptured(ctx->window, true);
    } else if (ctx->buySmoke || ctx->gunsmithSmoke || ctx->throwablesSmoke || ctx->operatorsSmoke || ctx->gearSmoke) {
        ctx->session.OpenBuyMenu(ctx->window);
        ctx->session.SetPreviewGameView(ctx->gameViewSmoke);
        if (ctx->gunsmithSmoke) ctx->session.SetStoreTab(game::StoreTab::Gunsmith);
        if (ctx->throwablesSmoke) {
            ctx->session.SetStoreTab(game::StoreTab::Throwables);
            ctx->session.SetPreviewItem("frag");
        }
        if (ctx->operatorsSmoke) {
            ctx->session.SetStoreTab(game::StoreTab::Operators);
        }
        if (ctx->gearSmoke) {
            ctx->session.SetStoreTab(game::StoreTab::Gear);
            ctx->session.SetPreviewItem("c4");
        }
        ctx->input.SetMouseCaptured(ctx->window, false);
    } else if (ctx->arsenalSmoke) {
        ctx->session.OpenArsenalMenu(ctx->window);
        ctx->input.SetMouseCaptured(ctx->window, false);
    } else if (ctx->setupSmoke) {
        ctx->session.OpenMatchSetupMenu(ctx->window);
        ctx->input.SetMouseCaptured(ctx->window, false);
    }
    if ((ctx->smokeTestFrames == 0 || ctx->titleSmoke) &&
        !ctx->fpsSmoke && !ctx->tpsSmoke && !ctx->adsSmoke && !ctx->buySmoke &&
        !ctx->gunsmithSmoke && !ctx->throwablesSmoke && !ctx->operatorsSmoke && !ctx->gearSmoke &&
        !ctx->arsenalSmoke && !ctx->setupSmoke) {
        ctx->session.EnterTitleScreen(ctx->window);
        ctx->input.SetMouseCaptured(ctx->window, false);
    }
    ctx->timer.Reset();
}

} // namespace

SDL_AppResult SDL_AppInit(void** appstate, int argc, char* argv[]) {
#ifdef _WIN32
    // WIN32_EXECUTABLE suppresses spawning a console window on launch;
    // if invoked from a parent terminal without redirected pipes, attach to it for logs.
    if (GetFileType(GetStdHandle(STD_OUTPUT_HANDLE)) == FILE_TYPE_UNKNOWN &&
        AttachConsole(ATTACH_PARENT_PROCESS)) {
        FILE* dummyOut = nullptr;
        FILE* dummyErr = nullptr;
        freopen_s(&dummyOut, "CONOUT$", "w", stdout);
        freopen_s(&dummyErr, "CONOUT$", "w", stderr);
    }
#endif
    engine::core::Log::Init();
    ENGINE_INFO("Starting Ironline Ops - 3D Tactical Arena (v0.1.0)");

    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR)) {
        ENGINE_FATAL("SDL_Init failed: {}", SDL_GetError());
        return SDL_APP_FAILURE;
    }

    auto ctx = std::make_unique<AppContext>();

    for (int i = 1; i < argc; ++i) {
        const std::string arg = argv[i];
        if (arg == "--smoke-test-frames" && i + 1 < argc) {
            ctx->smokeTestFrames = static_cast<uint64_t>(std::strtoull(argv[++i], nullptr, 10));
            ENGINE_INFO("Smoke test mode enabled: {} frames", ctx->smokeTestFrames);
        } else if (arg == "--screenshot" && i + 1 < argc) {
            ctx->screenshotPath = argv[++i];
        } else if (arg == "--title-smoke") {
            ctx->titleSmoke = true;
        } else if (arg == "--fire-smoke") {
            ctx->fireSmoke = true;
        } else if (arg == "--fps-smoke") {
            ctx->fpsSmoke = true;
        } else if (arg == "--tps-smoke") {
            ctx->tpsSmoke = true;
        } else if (arg == "--ads-smoke") {
            ctx->adsSmoke = true;
        } else if (arg == "--buy-smoke") {
            ctx->buySmoke = true;
        } else if (arg == "--gunsmith-smoke") {
            ctx->gunsmithSmoke = true;
        } else if (arg == "--throwables-smoke") {
            ctx->throwablesSmoke = true;
        } else if (arg == "--operators-smoke") {
            ctx->operatorsSmoke = true;
        } else if (arg == "--gear-smoke") {
            ctx->gearSmoke = true;
        } else if (arg == "--gameview-smoke") {
            ctx->gameViewSmoke = true;
        } else if (arg == "--arsenal-smoke") {
            ctx->arsenalSmoke = true;
        } else if (arg == "--setup-smoke") {
            ctx->setupSmoke = true;
        } else if (arg == "--windowed") {
            ctx->windowedFlag = true;
        } else if (arg == "--weapon" && i + 1 < argc) {
            ctx->weaponOverride = argv[++i];
        } else if (arg == "--backend-url" && i + 1 < argc) {
            ctx->backendUrlOverride = argv[++i];
        }
    }

    engine::core::Vfs::Init();
    ctx->config = engine::core::ConfigLoader::LoadEngineConfig();
    const auto preProfile = gameplay::progression::LocalProfileStore::Load();
    ctx->telemetryReporter.SetSessionMetadata("IronlineOpsClient", "0.1.0");
#if !defined(__EMSCRIPTEN__) && !defined(__ANDROID__)
    if (char* pref = SDL_GetPrefPath("IronlineOps", "IronlineOps")) {
        ctx->telemetryDir = (std::filesystem::path(pref) / "telemetry").string();
        SDL_free(pref);
    }
    engine::core::TelemetryReporter::InstallCrashHandler(ctx->telemetryDir, &ctx->telemetryReporter);
#endif

#if defined(__EMSCRIPTEN__)
    const bool wantFullscreen = false;
#else
    const bool wantFullscreen = (ctx->smokeTestFrames == 0) &&
        !ctx->windowedFlag && ctx->config.fullscreen && preProfile.fullscreen;
#endif
    int createW = static_cast<int>(ctx->config.windowWidth);
    int createH = static_cast<int>(ctx->config.windowHeight);
    SDL_WindowFlags winFlags = SDL_WINDOW_HIGH_PIXEL_DENSITY;
#if defined(__EMSCRIPTEN__)
    if (ctx->smokeTestFrames == 0) {
        createW = EM_ASM_INT({ return Math.max(320, Math.round(window.innerWidth || 1280)); });
        createH = EM_ASM_INT({ return Math.max(240, Math.round(window.innerHeight || 720)); });
    }
    winFlags |= SDL_WINDOW_RESIZABLE;
#else
    if (wantFullscreen) {
        const SDL_DisplayID primary = SDL_GetPrimaryDisplay();
        if (const SDL_DisplayMode* dm = primary ? SDL_GetDesktopDisplayMode(primary) : nullptr) {
            createW = dm->w;
            createH = dm->h;
        }
        winFlags |= SDL_WINDOW_FULLSCREEN | SDL_WINDOW_BORDERLESS;
    } else if (ctx->smokeTestFrames > 0 || ctx->config.borderless) {
        winFlags |= SDL_WINDOW_BORDERLESS;
    } else {
        winFlags |= SDL_WINDOW_RESIZABLE;
    }
#endif

    ctx->isFullscreen = wantFullscreen;
    ctx->window = SDL_CreateWindow(
        "Ironline Ops — 3D Tactical Arena",
        createW,
        createH,
        winFlags);
    if (!ctx->window) {
        ENGINE_FATAL("SDL_CreateWindow failed: {}", SDL_GetError());
        return SDL_APP_FAILURE;
    }
    if (wantFullscreen) {
        ApplyBorderlessFullscreen(ctx->window, true);
    } else if (ctx->smokeTestFrames > 0 || ctx->config.borderless) {
        SDL_SetWindowBordered(ctx->window, false);
    }

    if (auto iconImg = engine::assets::GltfLoader::LoadImageFromVfs("textures/app_icon.png")) {
        if (SDL_Surface* iconSurf = SDL_CreateSurfaceFrom(
                static_cast<int>(iconImg->width),
                static_cast<int>(iconImg->height),
                SDL_PIXELFORMAT_RGBA32,
                iconImg->rgba8.data(),
                static_cast<int>(iconImg->width * 4u))) {
            SDL_SetWindowIcon(ctx->window, iconSurf);
            SDL_DestroySurface(iconSurf);
        }
    }

    int pixelW = createW;
    int pixelH = createH;
    SDL_GetWindowSizeInPixels(ctx->window, &pixelW, &pixelH);

    if (!ctx->renderer.Init(
            ctx->window,
            static_cast<uint32_t>(pixelW),
            static_cast<uint32_t>(pixelH),
            ctx->config.rendererBackend,
            ctx->config.vsync)) {
        ENGINE_FATAL("Renderer initialization failed");
        SDL_DestroyWindow(ctx->window);
        return SDL_APP_FAILURE;
    }

    if (!ctx->backendUrlOverride.empty()) {
        ctx->session.SetBackendUrlOverride(ctx->backendUrlOverride);
    }

    if (!ctx->session.BeginBoot(&ctx->renderer, "maps/training_compound.json")) {
        ENGINE_FATAL("GameSession boot initialization failed");
        ctx->renderer.Shutdown();
        SDL_DestroyWindow(ctx->window);
        return SDL_APP_FAILURE;
    }

    // Smoke test launches finish loading deterministically before frame 1
    if (ctx->smokeTestFrames > 0) {
        while (!ctx->session.IsBootComplete()) {
            ctx->session.StepBoot();
        }
        ApplyLaunchMode(ctx.get());
    }

    ctx->timer.Reset();
    *appstate = ctx.release();
    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppEvent(void* appstate, SDL_Event* event) {
    auto* ctx = static_cast<AppContext*>(appstate);
    if (!ctx || !event) {
        return SDL_APP_CONTINUE;
    }

    const bool wasMenuOpen = ctx->session.IsMenuOpen();
    const bool allowUiInput = wasMenuOpen || ctx->session.IsChatInputActive();
    ctx->renderer.Overlay().ProcessEvent(*event, allowUiInput);
    ctx->input.ProcessEvent(*event);
    ctx->session.ProcessInputEvent(*event, ctx->window);
    if (wasMenuOpen && !ctx->session.IsMenuOpen()) {
        ctx->renderer.Overlay().ResetPointerState();
    }

    switch (event->type) {
    case SDL_EVENT_QUIT:
        return SDL_APP_SUCCESS;
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_RESIZED: {
        int pw = 0;
        int ph = 0;
        SDL_GetWindowSizeInPixels(ctx->window, &pw, &ph);
        if (pw > 0 && ph > 0) {
            ctx->renderer.OnResize(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph));
        }
        break;
    }
    case SDL_EVENT_WINDOW_FOCUS_LOST:
        ctx->input.ClearHeldInputs();
        ctx->input.SetMouseCaptured(ctx->window, false);
        break;
    case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (event->button.button == SDL_BUTTON_LEFT &&
            event->button.which != SDL_TOUCH_MOUSEID &&
            !ctx->session.IsMenuOpen() &&
            !ctx->session.IsChatInputActive() &&
            !ctx->session.IsTouchModeActive() &&
            !ctx->renderer.Overlay().WantsCaptureMouse() &&
            !ctx->input.IsMouseCaptured()) {
            ctx->input.SetMouseCaptured(ctx->window, true);
            ctx->input.ClearMouseButtons();
        }
        break;
    case SDL_EVENT_KEY_DOWN:
        if (!event->key.repeat) {
            if (event->key.scancode == SDL_SCANCODE_ESCAPE ||
                event->key.scancode == SDL_SCANCODE_AC_BACK) {
                if (ctx->session.IsChatInputActive()) {
                    ctx->session.CloseChatInput(ctx->window);
                    ctx->input.SetMouseCaptured(ctx->window, !ctx->session.IsTouchModeActive());
                } else {
                    ctx->session.TogglePauseMenu(ctx->window);
                    if (ctx->session.IsMenuOpen() || ctx->session.IsTouchModeActive()) {
                        ctx->input.SetMouseCaptured(ctx->window, false);
                    } else {
                        ctx->input.SetMouseCaptured(ctx->window, true);
                    }
                }
            } else if (event->key.scancode == SDL_SCANCODE_F1) {
                // TAB is reserved for the scoreboard - do not release/recapture the
                // mouse while the player holds it to view standings.
                ctx->input.SetMouseCaptured(ctx->window, !ctx->input.IsMouseCaptured());
            } else if (event->key.scancode == SDL_SCANCODE_F2) {
                const bool freeFly = ctx->session.ToggleFreeFlyCamera();
                ENGINE_INFO("Camera mode: {}", freeFly ? "FreeFly" : "Player");
            } else if (event->key.scancode == SDL_SCANCODE_F11 ||
                       (event->key.scancode == SDL_SCANCODE_RETURN && (event->key.mod & SDL_KMOD_ALT) != 0)) {
                ctx->isFullscreen = !ctx->isFullscreen;
                ApplyBorderlessFullscreen(ctx->window, ctx->isFullscreen);
            }
        }
        break;
    default:
        break;
    }

    return SDL_APP_CONTINUE;
}

SDL_AppResult SDL_AppIterate(void* appstate) {
    auto* ctx = static_cast<AppContext*>(appstate);
    if (!ctx) {
        return SDL_APP_FAILURE;
    }

    const float rawDt = ctx->timer.Tick();
    if (!ctx->session.IsBootComplete()) {
        ctx->session.RenderBootSplash(ctx->renderer, rawDt);
        ++ctx->splashFramesShown;
        // Present at least 1 splash frame immediately before executing heavy asset loads
        if (ctx->splashFramesShown >= 2) {
            ctx->session.StepBoot();
            if (ctx->session.IsBootComplete()) {
                ApplyLaunchMode(ctx);
            }
        }
        ctx->input.BeginFrame();
        return SDL_APP_CONTINUE;
    }
    const float dt = (ctx->fireSmoke || ctx->adsSmoke) ? std::max(rawDt, 1.0f / 60.0f) : rawDt;

    if (ctx->fireSmoke && ctx->smokeTestFrames > 0) {
        const uint64_t f = ctx->timer.FrameCount();
        if (f == 21 || f == 24 || f == 27 || f == 29) {
            SDL_Event fireEv{};
            fireEv.type = (f == 24 || f == 29) ? SDL_EVENT_MOUSE_BUTTON_UP : SDL_EVENT_MOUSE_BUTTON_DOWN;
            fireEv.button.button = SDL_BUTTON_LEFT;
            ctx->input.ProcessEvent(fireEv);
        }
    }
    if (ctx->adsSmoke && ctx->smokeTestFrames > 0 && ctx->timer.FrameCount() == 1) {
        SDL_Event adsEv{};
        adsEv.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        adsEv.button.button = SDL_BUTTON_RIGHT;
        ctx->input.ProcessEvent(adsEv);
    }

#if defined(__EMSCRIPTEN__)
    if (ctx->smokeTestFrames == 0) {
        const int cssW = EM_ASM_INT({ return Math.max(320, Math.round(window.innerWidth || 0)); });
        const int cssH = EM_ASM_INT({ return Math.max(240, Math.round(window.innerHeight || 0)); });
        int curW = 0, curH = 0;
        SDL_GetWindowSize(ctx->window, &curW, &curH);
        if (cssW > 0 && cssH > 0 && (curW != cssW || curH != cssH)) {
            SDL_SetWindowSize(ctx->window, cssW, cssH);
            int pw = 0, ph = 0;
            SDL_GetWindowSizeInPixels(ctx->window, &pw, &ph);
            if (pw > 0 && ph > 0) {
                ctx->renderer.OnResize(static_cast<uint32_t>(pw), static_cast<uint32_t>(ph));
            }
        }
    }
#endif

    const auto iterStart = std::chrono::steady_clock::now();
    const bool wasMenuBeforeUpdate = ctx->session.IsMenuOpen();
    const bool wasChatBeforeUpdate = ctx->session.IsChatInputActive();
    const bool allowTouchLook = ctx->session.IsTouchModeActive() && !wasMenuBeforeUpdate && !wasChatBeforeUpdate;
    if (!wasMenuBeforeUpdate && !wasChatBeforeUpdate &&
        (allowTouchLook || !ctx->renderer.Overlay().WantsCaptureMouse() || ctx->input.IsMouseCaptured())) {
        ctx->session.AccumulateFrameInput(ctx->input, ctx->window, rawDt);
    }
    const auto tBeforeUpdate = std::chrono::steady_clock::now();
    ctx->session.Update(ctx->input, ctx->window, dt);
    const auto tAfterUpdate = std::chrono::steady_clock::now();
    if (!wasMenuBeforeUpdate && !wasChatBeforeUpdate &&
        (ctx->session.IsMenuOpen() || ctx->session.IsChatInputActive())) {
        ctx->input.ClearHeldInputs();
        ctx->input.SetMouseCaptured(ctx->window, false);
    }

    ctx->session.Render(ctx->renderer);
    const auto tAfterRender = std::chrono::steady_clock::now();
    const bool menuBeforeHud = ctx->session.IsMenuOpen();
    ctx->session.RenderHud(ctx->timer.SmoothedFps(), dt, ctx->renderer.BackendName(), ctx->window, &ctx->renderer);
    const auto tAfterHud = std::chrono::steady_clock::now();
    if (menuBeforeHud && !ctx->session.IsMenuOpen()) {
        ctx->renderer.Overlay().ResetPointerState();
    }
    if (!ctx->screenshotPath.empty() && ctx->smokeTestFrames >= 2 &&
        ctx->timer.FrameCount() == (ctx->smokeTestFrames - 2)) {
        ctx->renderer.RequestScreenshot(ctx->screenshotPath);
    }
    ctx->renderer.EndFrame();
    const auto tAfterEndFrame = std::chrono::steady_clock::now();
    if (ctx->smokeTestFrames > 0 && ctx->timer.FrameCount() == (ctx->smokeTestFrames - 1)) {
        auto msOf = [](auto a, auto b) {
            return std::chrono::duration<float, std::milli>(b - a).count();
        };
        const bgfx::Stats* st = bgfx::getStats();
        const double toMs = (st && st->gpuTimerFreq > 0) ? (1000.0 / static_cast<double>(st->gpuTimerFreq)) : 0.0;
        const double gpuMs = st ? static_cast<double>(st->gpuTimeEnd - st->gpuTimeBegin) * toMs : 0.0;
        ENGINE_INFO("Smoke summary: {}x{} preset={} vsync={} draws={} | Update={:.2f}ms Render={:.2f}ms Hud={:.2f}ms EndFrame={:.2f}ms gpuMs={:.2f}",
            ctx->renderer.Width(), ctx->renderer.Height(),
            static_cast<int>(ctx->renderer.QualitySettings().preset),
            ctx->renderer.IsVsync() ? 1 : 0,
            st ? st->numDraw : 0u,
            msOf(tBeforeUpdate, tAfterUpdate), msOf(tAfterUpdate, tAfterRender),
            msOf(tAfterRender, tAfterHud), msOf(tAfterHud, tAfterEndFrame), gpuMs);
    }
    ctx->input.BeginFrame();

    const float cpuFrameMs = std::chrono::duration<float, std::milli>(
        std::chrono::steady_clock::now() - iterStart).count();
    ctx->telemetry.RecordFrame(
        cpuFrameMs,
        dt * 1000.0f,
        cpuFrameMs * 0.5f,
        0u,
        0u,
        ctx->timer.SmoothedFps());
    if ((ctx->telemetry.TotalFrames() % 60u) == 0u) {
        ctx->telemetryReporter.UpdateFrameMetrics(
            ctx->telemetry.Latest(),
            ctx->telemetry.PeakCpuFrameMs(),
            ctx->telemetry.ComputeP95CpuFrameMs(),
            ctx->telemetry.MinObservedFps(),
            ctx->telemetry.PeakNetRttMs(),
            ctx->telemetry.TotalFrames());
    }

    if (ctx->session.ConsumeMouseCaptureRequest() &&
        !ctx->session.IsMenuOpen() &&
        !ctx->session.IsChatInputActive() &&
        !ctx->session.IsTouchModeActive()) {
        ctx->input.SetMouseCaptured(ctx->window, true);
    }
    if (ctx->session.ConsumeQuitRequest()) {
        return SDL_APP_SUCCESS;
    }

    if (ctx->smokeTestFrames > 0 && ctx->timer.FrameCount() >= ctx->smokeTestFrames) {
        ENGINE_INFO("Smoke test reached {} frames; exiting cleanly.", ctx->smokeTestFrames);
        return SDL_APP_SUCCESS;
    }

    return SDL_APP_CONTINUE;
}

void SDL_AppQuit(void* appstate, SDL_AppResult /*result*/) {
    auto* ctx = static_cast<AppContext*>(appstate);
    if (ctx) {
#ifndef __EMSCRIPTEN__
        engine::core::TelemetryReporter::UninstallCrashHandler();
        if (!ctx->telemetryDir.empty() && ctx->smokeTestFrames == 0) {
            ctx->telemetryReporter.UpdateFrameMetrics(
                ctx->telemetry.Latest(),
                ctx->telemetry.PeakCpuFrameMs(),
                ctx->telemetry.ComputeP95CpuFrameMs(),
                ctx->telemetry.MinObservedFps(),
                ctx->telemetry.PeakNetRttMs(),
                ctx->telemetry.TotalFrames());
            ctx->telemetryReporter.FlushReportToFile(
                (std::filesystem::path(ctx->telemetryDir) / "session_telemetry_latest.json").string(),
                "clean_shutdown");
        }
#endif
        ctx->session.Shutdown(&ctx->renderer);
        ctx->renderer.Shutdown();
        if (ctx->window) {
            SDL_DestroyWindow(ctx->window);
            ctx->window = nullptr;
        }
        delete ctx;
    }
    SDL_Quit();
    engine::core::Log::Shutdown();
}
