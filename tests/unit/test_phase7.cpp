#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/input/InputActions.hpp"
#include "engine/input/InputState.hpp"
#include "engine/input/MobileInput.hpp"
#include "gameplay/progression/LocalProfile.hpp"

#include <SDL3/SDL_events.h>
#include <filesystem>
#include <nlohmann/json.hpp>

using Catch::Approx;

TEST_CASE("Localization loads all four languages and resolves fallbacks cleanly", "[phase7][localization]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    REQUIRE(engine::core::Localization::LoadFromVfs("config/localization.json"));
    const auto& langs = engine::core::Localization::SupportedLanguages();
    REQUIRE(langs.size() == 4u);

    REQUIRE(engine::core::Localization::SetLanguage("en"));
    const std::string enPlay = engine::core::Localization::Tr("menu.play_match", "PLAY MATCH");
    REQUIRE(enPlay == "PLAY MATCH");

    REQUIRE(engine::core::Localization::SetLanguage("es"));
    REQUIRE(std::string(engine::core::Localization::Tr("menu.play_match", "FALLBACK")) != enPlay);
    REQUIRE(std::string(engine::core::Localization::Tr("settings.title", "SETTINGS")) == "AJUSTES");

    REQUIRE(engine::core::Localization::SetLanguage("fr"));
    REQUIRE(std::string(engine::core::Localization::Tr("pause.title", "MATCH PAUSED")) == "PARTIE EN PAUSE");

    REQUIRE(engine::core::Localization::SetLanguage("de"));
    REQUIRE(std::string(engine::core::Localization::Tr("summary.play_again", "PLAY AGAIN")) == "ERNEUT SPIELEN");

    REQUIRE(std::string(engine::core::Localization::Tr("nonexistent.key.xyz", "DEFAULT FALLBACK")) == "DEFAULT FALLBACK");
    REQUIRE_FALSE(engine::core::Localization::SetLanguage("xx_invalid"));
    REQUIRE(engine::core::Localization::CurrentLanguage() == "de");

    REQUIRE(engine::core::Localization::SetLanguage("en"));
}

TEST_CASE("InputActionMapper supports full key rebinding and LocalProfileStore persists UX settings", "[phase7][input][profile]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    engine::input::InputActionMapper mapper;
    REQUIRE(mapper.BoundScancode(engine::input::BindableAction::MoveForward) == SDL_SCANCODE_W);
    REQUIRE(mapper.BoundScancode(engine::input::BindableAction::Armory) == SDL_SCANCODE_B);

    mapper.SetKeyBinding(engine::input::BindableAction::MoveForward, SDL_SCANCODE_I);
    REQUIRE(mapper.BoundScancode(engine::input::BindableAction::MoveForward) == SDL_SCANCODE_I);

    engine::input::InputState input;
    input.BeginFrame();
    SDL_Event keyDown{};
    keyDown.type = SDL_EVENT_KEY_DOWN;
    keyDown.key.scancode = SDL_SCANCODE_I;
    keyDown.key.down = true;
    input.ProcessEvent(keyDown);

    const auto cmd = mapper.SampleTickCommand(input, 1u, 1u, 1.0f / 60.0f);
    REQUIRE(cmd.moveForward == Approx(1.0f));

    mapper.ResetDefaultBindings();
    REQUIRE(mapper.BoundScancode(engine::input::BindableAction::MoveForward) == SDL_SCANCODE_W);

    const auto tmpPath = (std::filesystem::temp_directory_path() / "fps_phase7_profile_test.json").string();
    std::filesystem::remove(tmpPath);

    gameplay::progression::LocalProfileData prof;
    prof.playerName = "AccessibilityTester";
    prof.cameraShakeScale = 0.35f;
    prof.colorblindMode = 2u;
    prof.scopeReticleStyle = 1u;
    prof.ssaoEnabled = false;
    prof.languageCode = "fr";
    prof.keyBindings["move_forward"] = static_cast<int32_t>(SDL_SCANCODE_I);
    prof.keyBindings["armory"] = static_cast<int32_t>(SDL_SCANCODE_O);
    REQUIRE(gameplay::progression::LocalProfileStore::Save(prof, tmpPath));

    const auto loaded = gameplay::progression::LocalProfileStore::Load(tmpPath);
    REQUIRE(loaded.playerName == "AccessibilityTester");
    REQUIRE(loaded.cameraShakeScale == Approx(0.35f));
    REQUIRE(loaded.colorblindMode == 2u);
    REQUIRE(loaded.scopeReticleStyle == 1u);
    REQUIRE_FALSE(loaded.ssaoEnabled);
    REQUIRE(loaded.languageCode == "fr");
    REQUIRE(loaded.keyBindings.at("move_forward") == static_cast<int32_t>(SDL_SCANCODE_I));
    REQUIRE(loaded.keyBindings.at("armory") == static_cast<int32_t>(SDL_SCANCODE_O));

    std::filesystem::remove(tmpPath);
}

TEST_CASE("Map tooling outputs and ozz animation manifest exist cleanly in VFS", "[phase7][tools][ozz]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    std::string arenasTxt;
    REQUIRE(engine::core::Vfs::ReadText("config/arenas.json", arenasTxt));
    const auto arenasJson = nlohmann::json::parse(arenasTxt);
    REQUIRE(arenasJson["arenas"].size() >= 9u);

    std::string rectsTxt;
    REQUIRE(engine::core::Vfs::ReadText("config/minimap_rects.json", rectsTxt));
    const auto rectsJson = nlohmann::json::parse(rectsTxt);
    for (const char* mapId : {
        "training_compound", "urban_courtyard", "cargo_depot",
        "industrial_foundry", "desert_outpost", "arctic_outpost",
        "metro_bunker", "skyline_helipad", "bio_greenhouse"
    }) {
        REQUIRE(rectsJson.contains(mapId));
        REQUIRE(rectsJson[mapId]["rectCount"].get<int>() > 0);
    }

    std::string navTxt;
    REQUIRE(engine::core::Vfs::ReadText("config/navmesh_preview.json", navTxt));
    const auto navJson = nlohmann::json::parse(navTxt);
    REQUIRE(navJson["maps"].size() >= 9u);
    REQUIRE(navJson["maps"].size() == arenasJson["arenas"].size());
    for (const auto& entry : navJson["maps"]) {
        REQUIRE(entry["walkablePercent"].get<double>() > 35.0);
    }

    std::string animTxt;
    REQUIRE(engine::core::Vfs::ReadText("animations/characters_anim_manifest.json", animTxt));
    const auto animJson = nlohmann::json::parse(animTxt);
    REQUIRE(animJson["operators"].size() == 7u);
    bool foundStriker = false;
    for (const auto& op : animJson["operators"]) {
        REQUIRE(op["jointCount"].get<int>() > 0);
        if (op["operatorId"] == "striker") {
            foundStriker = true;
            REQUIRE(op["clipCount"].get<int>() >= 10);
        }
    }
    REQUIRE(foundStriker);
}

TEST_CASE("Mobile multi-touch zones, drag-aim while firing, gyro routing, and profile settings work cleanly", "[phase7][mobile][touch][gyro]") {
    engine::input::MobileSensorAndTouch mobile;
    mobile.SetTouchControlsEnabled(true);

    // 1. Verify viewport bounds and zero overlap between touch controls at Web landscape, Android 1080p, and Web portrait
    auto verifyNoZoneOverlaps = [&](float vw, float vh) {
        mobile.UpdateLayout(vw, vh, 1.0f);
        const auto& lay = mobile.Layout();
        for (size_t i = 0; i < lay.zones.size(); ++i) {
            const auto& a = lay.zones[i];
            REQUIRE(a.visible);
            REQUIRE(a.cx - a.halfW >= 0.0f);
            REQUIRE(a.cx + a.halfW <= vw);
            REQUIRE(a.cy - a.halfH >= 0.0f);
            REQUIRE(a.cy + a.halfH <= vh);
            for (size_t j = i + 1; j < lay.zones.size(); ++j) {
                const auto& b = lay.zones[j];
                if (a.isCircle && b.isCircle) {
                    const float dx = a.cx - b.cx;
                    const float dy = a.cy - b.cy;
                    const float minD = a.radius + b.radius + 1.0f;
                    INFO("Circle overlap at " << vw << "x" << vh << " between zones " << i << " and " << j);
                    REQUIRE(dx * dx + dy * dy >= minD * minD);
                } else {
                    const bool sepX = (a.cx + a.halfW + 1.0f <= b.cx - b.halfW) || (b.cx + b.halfW + 1.0f <= a.cx - a.halfW);
                    const bool sepY = (a.cy + a.halfH + 1.0f <= b.cy - b.halfH) || (b.cy + b.halfH + 1.0f <= a.cy - a.halfH);
                    INFO("Box overlap at " << vw << "x" << vh << " between zones " << i << " and " << j);
                    REQUIRE((sepX || sepY));
                }
            }
        }
    };
    verifyNoZoneOverlaps(850.0f, 392.0f);
    verifyNoZoneOverlaps(2340.0f, 1080.0f);
    verifyNoZoneOverlaps(390.0f, 844.0f);

    mobile.UpdateLayout(850.0f, 392.0f, 1.0f);
    const auto landscapeLayout = mobile.Layout();
    REQUIRE_FALSE(landscapeLayout.isPortrait);

    mobile.UpdateLayout(390.0f, 844.0f, 1.0f);
    const auto portraitLayout = mobile.Layout();
    REQUIRE(portraitLayout.isPortrait);
    // Ensure top-right pause/armory utility pills stay below the top clock bar in narrow portrait
    const auto& pPause = portraitLayout.zones[static_cast<size_t>(engine::input::TouchButtonId::Pause)];
    REQUIRE(pPause.cy > 80.0f);
    REQUIRE(pPause.cx + pPause.halfW <= 390.0f);

    // Return to landscape for multi-finger simultaneous simulation
    mobile.UpdateLayout(850.0f, 392.0f, 1.0f);
    const auto& fireZone = mobile.Layout().zones[static_cast<size_t>(engine::input::TouchButtonId::Fire)];
    const auto& adsZone = mobile.Layout().zones[static_cast<size_t>(engine::input::TouchButtonId::Ads)];
    const auto& pauseZone = mobile.Layout().zones[static_cast<size_t>(engine::input::TouchButtonId::Pause)];

    // Finger 1: Left analog virtual stick push forward-right
    SDL_Event f1Down{};
    f1Down.type = SDL_EVENT_FINGER_DOWN;
    f1Down.tfinger.fingerID = 101;
    f1Down.tfinger.x = 0.16f;
    f1Down.tfinger.y = 0.72f;
    mobile.ProcessEvent(f1Down);
    REQUIRE(mobile.TouchState().moveStickActive);

    SDL_Event f1Move{};
    f1Move.type = SDL_EVENT_FINGER_MOTION;
    f1Move.tfinger.fingerID = 101;
    f1Move.tfinger.x = 0.20f;
    f1Move.tfinger.y = 0.56f;
    mobile.ProcessEvent(f1Move);
    REQUIRE(mobile.TouchState().moveY > 0.5f);
    REQUIRE(mobile.TouchState().moveX > 0.0f);

    // Finger 2 (simultaneous): Press Fire button AND drag right-up to track target
    SDL_Event f2Down{};
    f2Down.type = SDL_EVENT_FINGER_DOWN;
    f2Down.tfinger.fingerID = 202;
    f2Down.tfinger.x = fireZone.cx / 850.0f;
    f2Down.tfinger.y = fireZone.cy / 392.0f;
    mobile.ProcessEvent(f2Down);
    REQUIRE(mobile.TouchState().fireHeld);
    REQUIRE(mobile.TouchState().firePressed);

    SDL_Event f2Drag{};
    f2Drag.type = SDL_EVENT_FINGER_MOTION;
    f2Drag.tfinger.fingerID = 202;
    f2Drag.tfinger.x = f2Down.tfinger.x + 0.05f;
    f2Drag.tfinger.y = f2Down.tfinger.y - 0.04f;
    f2Drag.tfinger.dx = 0.05f;
    f2Drag.tfinger.dy = -0.04f;
    mobile.ProcessEvent(f2Drag);

    // Finger 3 (simultaneous): Tap ADS toggle & tap Pause button
    SDL_Event f3Ads{};
    f3Ads.type = SDL_EVENT_FINGER_DOWN;
    f3Ads.tfinger.fingerID = 303;
    f3Ads.tfinger.x = adsZone.cx / 850.0f;
    f3Ads.tfinger.y = adsZone.cy / 392.0f;
    mobile.ProcessEvent(f3Ads);
    REQUIRE(mobile.TouchState().adsHeld);

    SDL_Event f4Pause{};
    f4Pause.type = SDL_EVENT_FINGER_DOWN;
    f4Pause.tfinger.fingerID = 404;
    f4Pause.tfinger.x = pauseZone.cx / 850.0f;
    f4Pause.tfinger.y = pauseZone.cy / 392.0f;
    mobile.ProcessEvent(f4Pause);
    REQUIRE(mobile.ConsumePausePressed());
    REQUIRE_FALSE(mobile.ConsumePausePressed());

    float touchYaw = 0.0f, touchPitch = 0.0f;
    mobile.ConsumeTouchLookDelta(touchYaw, touchPitch);
    REQUIRE(touchYaw > 1.0f);
    REQUIRE(touchPitch > 1.0f);

    // Consuming again yields 0 (never double-counted on high-Hz phones)
    mobile.ConsumeTouchLookDelta(touchYaw, touchPitch);
    REQUIRE(touchYaw == Approx(0.0f));
    REQUIRE(touchPitch == Approx(0.0f));

    // Web external gyro injection respects gyroAdsOnly & gyroEnabled flags
    engine::input::MobileSensorAndTouch::PushExternalGyroDelta(3.5f, -1.2f);
    float gYaw = 0.0f, gPitch = 0.0f;
    mobile.SampleGyroDelta(1.0f / 60.0f, SDL_ORIENTATION_LANDSCAPE, true, true, true, gYaw, gPitch);
    REQUIRE(gYaw == Approx(3.5f).margin(0.01f));
    REQUIRE(gPitch == Approx(-1.2f).margin(0.01f));

    // Touch look sensitivity works independently even when gyroEnabled is false
    engine::input::InputActionMapper mapper;
    auto mCfg = mapper.GetSettings();
    mCfg.gyroEnabled = false;
    mCfg.gyroSensitivity = 0.0f;
    mCfg.touchLookSensitivity = 1.5f;
    mapper.SetSettings(mCfg);

    engine::input::InputState input;
    input.BeginFrame();
    // Synthetic touch-mouse events must NOT trigger false desktop fire or mouse capture look
    SDL_Event synthTouchDown{};
    synthTouchDown.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    synthTouchDown.button.which = SDL_TOUCH_MOUSEID;
    synthTouchDown.button.button = SDL_BUTTON_LEFT;
    input.ProcessEvent(synthTouchDown);
    REQUIRE_FALSE(input.IsMouseButtonDown(engine::input::MouseButton::Left));

    mapper.AccumulateFrameLook(input, 10.0f, 10.0f, 4.0f, -2.0f);
    const auto cmd = mapper.SampleTickCommand(input, 1u, 1u, 1.0f / 60.0f);
    REQUIRE(cmd.lookYawDelta == Approx(6.0f));
    REQUIRE(cmd.lookPitchDelta == Approx(-3.0f));

    // Release fingers cleanly clears stick/fire states
    SDL_Event f1Up{}; f1Up.type = SDL_EVENT_FINGER_UP; f1Up.tfinger.fingerID = 101;
    SDL_Event f2Up{}; f2Up.type = SDL_EVENT_FINGER_UP; f2Up.tfinger.fingerID = 202;
    mobile.ProcessEvent(f1Up);
    mobile.ProcessEvent(f2Up);
    REQUIRE_FALSE(mobile.TouchState().moveStickActive);
    REQUIRE_FALSE(mobile.TouchState().fireHeld);
    REQUIRE(mobile.TouchState().moveX == Approx(0.0f));
    REQUIRE(mobile.TouchState().moveY == Approx(0.0f));

    // LocalProfile persists mobile & gyro configuration fields
    const auto tmpProf = (std::filesystem::temp_directory_path() / "fps_phase7_mobile_profile.json").string();
    std::filesystem::remove(tmpProf);
    gameplay::progression::LocalProfileData saveP;
    saveP.gyroEnabled = false;
    saveP.gyroAdsOnly = true;
    saveP.gyroSensitivity = 1.65f;
    saveP.touchLookSensitivity = 1.85f;
    saveP.touchControlsOverride = 1;
    saveP.touchAdsToggle = false;
    saveP.touchHudOpacity = 0.62f;
    saveP.touchButtonScale = 1.25f;
    REQUIRE(gameplay::progression::LocalProfileStore::Save(saveP, tmpProf));

    const auto loadP = gameplay::progression::LocalProfileStore::Load(tmpProf);
    REQUIRE_FALSE(loadP.gyroEnabled);
    REQUIRE(loadP.gyroAdsOnly);
    REQUIRE(loadP.gyroSensitivity == Approx(1.65f));
    REQUIRE(loadP.touchLookSensitivity == Approx(1.85f));
    REQUIRE(loadP.touchControlsOverride == 1);
    REQUIRE_FALSE(loadP.touchAdsToggle);
    REQUIRE(loadP.touchHudOpacity == Approx(0.62f));
    REQUIRE(loadP.touchButtonScale == Approx(1.25f));
    std::filesystem::remove(tmpProf);
}
