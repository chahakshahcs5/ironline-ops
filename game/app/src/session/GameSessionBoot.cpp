#include "GameSession.hpp"
#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Localization.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/networking/ENetTransport.hpp"
#include "engine/physics/PhysicsLayers.hpp"
#include "scene/ActorRenderer.hpp"
#include "scene/WorldPropRenderer.hpp"
#include "ui/widgets/UiTheme.hpp"

#include <SDL3/SDL_mouse.h>
#include <SDL3/SDL_scancode.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <nlohmann/json.hpp>

namespace game {

bool GameSession::LoadSelectedMap(const std::string& mapConfigPath) {
    if (!engine::scene::MapConfig::LoadFromVfsOrFile(mapConfigPath, m_mapConfig)) {
        ENGINE_ERROR("GameSession: failed to load map '{}'", mapConfigPath);
        return false;
    }

    m_matchSettings.mapConfigPath = mapConfigPath;
    m_mapLight.directionToLight = m_mapConfig.lighting.sunDirection;
    m_mapLight.color = m_mapConfig.lighting.sunColor;
    m_mapLight.intensity = m_mapConfig.lighting.sunIntensity;
    m_mapLight.ambientColor = m_mapConfig.lighting.ambientColor;

    m_mapCpuModel = engine::assets::GltfLoader::LoadFromVfs(m_mapConfig.visualModel, 1024u);
    if (!m_mapCpuModel) {
        ENGINE_ERROR("GameSession: failed to load visual model '{}'", m_mapConfig.visualModel);
        return false;
    }
    m_arenaModel.Destroy();
    m_arenaModel.Upload(*m_mapCpuModel);

    m_mapMinimapRects.clear();
    const float boundSpanX = std::max(20.0f, m_mapConfig.boundsMax.x - m_mapConfig.boundsMin.x);
    const float boundSpanZ = std::max(20.0f, m_mapConfig.boundsMax.z - m_mapConfig.boundsMin.z);
    for (const auto& inst : m_mapCpuModel->instances) {
        glm::vec3 iMin(1e9f);
        glm::vec3 iMax(-1e9f);
        bool hasVerts = false;
        for (const auto& prim : inst.primitives) {
            for (const auto& v : prim.vertices) {
                const glm::vec3 wp = glm::vec3(inst.worldTransform * glm::vec4(v.position, 1.0f));
                iMin = glm::min(iMin, wp);
                iMax = glm::max(iMax, wp);
                hasVerts = true;
            }
        }
        if (!hasVerts) continue;
        const glm::vec3 sz = iMax - iMin;
        if (sz.x > boundSpanX * 0.72f && sz.z > boundSpanZ * 0.72f) continue;
        if (iMax.y <= 0.35f || iMin.y >= 4.2f) continue;
        if (sz.x < 0.25f && sz.z < 0.25f) continue;
        m_mapMinimapRects.push_back(MinimapObstacleRect{iMin.x, iMin.z, iMax.x, iMax.z, iMax.y - iMin.y});
    }
    if (m_mapMinimapRects.empty()) {
        std::string rectsJsonText;
        if (engine::core::Vfs::ReadText("config/minimap_rects.json", rectsJsonText)) {
            try {
                const auto j = nlohmann::json::parse(rectsJsonText);
                if (j.contains(m_mapConfig.id) && j[m_mapConfig.id].contains("rects") &&
                    j[m_mapConfig.id]["rects"].is_array()) {
                    for (const auto& r : j[m_mapConfig.id]["rects"]) {
                        m_mapMinimapRects.push_back(MinimapObstacleRect{
                            r.value("minX", 0.0f),
                            r.value("minZ", 0.0f),
                            r.value("maxX", 0.0f),
                            r.value("maxZ", 0.0f),
                            r.value("height", 1.0f),
                        });
                    }
                }
            } catch (const std::exception& e) {
                ENGINE_WARN("GameSession: failed to parse config/minimap_rects.json: {}", e.what());
            }
        }
    }
    return true;
}

bool GameSession::BeginBoot(engine::renderer::Renderer* renderer, const std::string& mapConfigPath) {
    m_profile = gameplay::progression::LocalProfileStore::Load();

    std::string resolvedBackendUrl = m_profile.backendUrl;
    if (!m_backendUrlOverride.empty()) {
        resolvedBackendUrl = m_backendUrlOverride;
    } else if (const std::string envBackend = engine::core::ConfigLoader::GetEnvVar("FPS_BACKEND_URL"); !envBackend.empty()) {
        resolvedBackendUrl = envBackend;
    }
    if (resolvedBackendUrl.empty()) {
        resolvedBackendUrl = "http://127.0.0.1:3000";
    }
    m_profile.backendUrl = resolvedBackendUrl;
    std::snprintf(m_backendUrlBuf, sizeof(m_backendUrlBuf), "%s", resolvedBackendUrl.c_str());
    m_backend.SetBaseUrl(resolvedBackendUrl);
    if ((!m_profile.authToken.empty() || !m_profile.authRefreshToken.empty()) && !m_profile.authUsername.empty()) {
        m_backend.RestoreSession(
            m_profile.authAccountId,
            m_profile.authUsername,
            m_profile.authToken,
            m_profile.authRefreshToken);
    }

    m_mobileInput.SetTouchOverride(m_profile.touchControlsOverride);
    m_mobileInput.SetAdsToggleMode(m_profile.touchAdsToggle);
    m_mobileInput.InitSensors();
    m_audio.Init();
    m_audio.SetVolumes(engine::audio::AudioVolumeSettings{
        m_profile.masterVolume,
        m_profile.effectsVolume,
        m_profile.musicVolume,
        m_profile.voiceVolume,
        m_profile.uiVolume
    });
    engine::core::Localization::LoadFromVfs("config/localization.json");
    engine::core::Localization::SetLanguage(m_profile.languageCode);

    if (renderer && !bgfx::isValid(m_splashIconTex)) {
        if (auto iconImg = engine::assets::GltfLoader::LoadImageFromVfs("textures/app_icon.png")) {
            m_splashIconTex = renderer->CreateTextureRGBA8(iconImg->width, iconImg->height, iconImg->rgba8.data());
        }
    }

    m_bootMapPath = mapConfigPath;
    m_bootStage = BootStage::Databases;
    m_bootComplete = false;
    m_bootProgress = 0.06f;
    m_splashDisplayProgress = 0.02f;
    m_splashAnimTime = 0.0f;
    m_bootStatus = "INITIALIZING TACTICAL DATABASES...";
    return true;
}

bool GameSession::StepBoot() {
    if (m_bootComplete) {
        return true;
    }

    switch (m_bootStage) {
    case BootStage::Databases: {
        if (!m_weaponDb.LoadFromVfs("config/weapons.json")) {
            ENGINE_ERROR("GameSession: failed to load weapons.json");
            m_bootComplete = true;
            return false;
        }
        m_attachmentDb.LoadFromVfs("config/attachments.json");
        m_throwableDb.LoadFromVfs("config/throwables.json");
        m_operatorDb.LoadFromVfs("config/operators.json");
        m_arenaCatalog.LoadFromVfs("config/arenas.json");
        m_allArenaPreviewRects.clear();
        {
            std::string allRectsJson;
            if (engine::core::Vfs::ReadText("config/minimap_rects.json", allRectsJson)) {
                try {
                    const auto j = nlohmann::json::parse(allRectsJson);
                    for (auto it = j.begin(); it != j.end(); ++it) {
                        if (!it.value().is_object()) continue;
                        ArenaPreviewRectSet entry;
                        if (it.value().contains("boundsMin") && it.value()["boundsMin"].is_array() && it.value()["boundsMin"].size() >= 3) {
                            entry.boundsMinXZ = glm::vec2(it.value()["boundsMin"][0].get<float>(), it.value()["boundsMin"][2].get<float>());
                        }
                        if (it.value().contains("boundsMax") && it.value()["boundsMax"].is_array() && it.value()["boundsMax"].size() >= 3) {
                            entry.boundsMaxXZ = glm::vec2(it.value()["boundsMax"][0].get<float>(), it.value()["boundsMax"][2].get<float>());
                        }
                        if (it.value().contains("rects") && it.value()["rects"].is_array()) {
                            for (const auto& r : it.value()["rects"]) {
                                entry.rects.push_back(MinimapObstacleRect{
                                    r.value("minX", 0.0f),
                                    r.value("minZ", 0.0f),
                                    r.value("maxX", 0.0f),
                                    r.value("maxZ", 0.0f),
                                    r.value("height", 1.0f),
                                });
                            }
                        }
                        m_allArenaPreviewRects[it.key()] = std::move(entry);
                    }
                } catch (const std::exception& e) {
                    ENGINE_WARN("GameSession: failed to preload config/minimap_rects.json: {}", e.what());
                }
            }
        }
        m_graphicsCatalog.LoadFromVfs("config/graphics_presets.json");
        m_mutatorDb.LoadFromVfs("config/mutators.json");
        m_backend.FetchWeeklyMutators();
        if (!m_modeDb.LoadFromVfs("config/game_modes.json")) {
            ENGINE_ERROR("GameSession: failed to load game_modes.json");
            m_bootComplete = true;
            return false;
        }
        m_vfx.Init();
        for (const char* preClip : {
            "audio/shot_rifle_0.wav", "audio/shot_rifle_1.wav", "audio/shot_rifle_2.wav",
            "audio/shot_ak_0.wav", "audio/shot_ak_1.wav", "audio/shot_ak_2.wav",
            "audio/shot_pistol_0.wav", "audio/shot_pistol_1.wav", "audio/shot_pistol_2.wav",
            "audio/shot_revolver_0.wav", "audio/shot_revolver_1.wav", "audio/shot_revolver_2.wav",
            "audio/shot_smg_0.wav", "audio/shot_smg_1.wav", "audio/shot_smg_2.wav",
            "audio/shot_lmg_0.wav", "audio/shot_lmg_1.wav", "audio/shot_lmg_2.wav",
            "audio/shot_shotgun_0.wav", "audio/shot_shotgun_1.wav", "audio/shot_shotgun_2.wav",
            "audio/shot_sniper_0.wav", "audio/shot_sniper_1.wav", "audio/shot_sniper_2.wav",
            "audio/shot_silenced_pistol_0.wav", "audio/shot_silenced_pistol_1.wav",
            "audio/shot_silenced_smg_0.wav", "audio/shot_silenced_smg_1.wav",
            "audio/shot_silenced_rifle_0.wav", "audio/shot_silenced_rifle_1.wav",
            "audio/shot_silenced_sniper_0.wav", "audio/shot_silenced_sniper_1.wav",
            "audio/shot_dist_rifle_0.wav", "audio/shot_dist_rifle_1.wav",
            "audio/shot_dist_heavy_0.wav", "audio/shot_dist_heavy_1.wav",
            "audio/shot_dist_pistol_0.wav", "audio/shot_dist_pistol_1.wav",
            "audio/shot_launcher.wav", "audio/shot_50bmg_0.wav", "audio/shot_50bmg_1.wav", "audio/shot_50bmg_2.wav",
            "audio/shot_crossbow.wav", "audio/shot_deagle_0.wav", "audio/shot_deagle_1.wav", "audio/shot_deagle_2.wav",
            "audio/shot_autoshotgun_0.wav", "audio/shot_autoshotgun_1.wav", "audio/shot_autoshotgun_2.wav",
            "audio/impact_concrete_0.wav", "audio/impact_concrete_1.wav", "audio/impact_concrete_2.wav", "audio/impact_concrete_3.wav",
            "audio/impact_metal_0.wav", "audio/impact_metal_1.wav", "audio/impact_metal_2.wav", "audio/impact_metal_3.wav",
            "audio/impact_wood_0.wav", "audio/impact_wood_1.wav", "audio/impact_wood_2.wav", "audio/impact_wood_3.wav",
            "audio/impact_sand_0.wav", "audio/impact_sand_1.wav", "audio/impact_sand_2.wav", "audio/impact_sand_3.wav",
            "audio/impact_flesh_0.wav", "audio/impact_flesh_1.wav", "audio/impact_flesh_2.wav", "audio/impact_flesh_3.wav",
            "audio/bullet_whiz_0.wav", "audio/bullet_whiz_1.wav", "audio/bullet_whiz_2.wav", "audio/bullet_whiz_3.wav",
            "audio/bullet_whiz_sub_0.wav", "audio/bullet_whiz_sub_1.wav",
            "audio/armor_hit_0.wav", "audio/armor_hit_1.wav", "audio/armor_hit_2.wav",
            "audio/armor_break_0.wav", "audio/armor_break_1.wav",
            "audio/hitmarker_0.wav", "audio/hitmarker_1.wav", "audio/hitmarker_2.wav",
            "audio/headshot_0.wav", "audio/headshot_1.wav", "audio/headshot_2.wav",
            "audio/ricochet_0.wav", "audio/ricochet_1.wav", "audio/ricochet_2.wav", "audio/ricochet_3.wav",
            "audio/shell_clink_0.wav", "audio/shell_clink_1.wav", "audio/shell_clink_2.wav",
            "audio/melee_katana.wav", "audio/zombie_groan.wav",
            "audio/reload_launcher.wav", "audio/reload_pistol.wav", "audio/reload_sniper.wav",
            "audio/dry_fire.wav", "audio/emp_pulse.wav", "audio/jammer_hum.wav",
            "audio/door_open.wav", "audio/door_close.wav",
            "audio/footstep.wav", "audio/footstep_metal.wav", "audio/footstep_sand.wav",
            "audio/jump_effort.wav", "audio/explosion.wav", "audio/reload.wav",
            "audio/vo/vo_ready.wav", "audio/vo/vo_go.wav", "audio/vo/vo_reloading.wav",
            "audio/vo/vo_frag_out.wav", "audio/vo/vo_objective_achieved.wav",
            "audio/vo/vo_target_down.wav", "audio/vo/vo_final_round.wav",
            "audio/vo/vo_you_win.wav", "audio/vo/vo_you_lose.wav"
        }) {
            m_audio.Prewarm(preClip);
        }

        const auto* eqOp = m_operatorDb.Find(m_profile.equippedOperatorId);
        if (!eqOp) eqOp = &m_operatorDb.DefaultOperator();
        std::string safeModeId = m_profile.preferredModeId;
        if (const auto* mDef = m_modeDb.Find(safeModeId); mDef && !mDef->IsUnlocked(m_profile.offlineXp)) {
            safeModeId = "tdm";
            m_profile.preferredModeId = "tdm";
        }
        m_matchSettings.modeId = safeModeId;
        m_matchSettings.playerName = m_profile.playerName;
        m_matchSettings.startingWeaponId = m_profile.preferredWeaponId;
        m_matchSettings.startingSidearmId = m_profile.preferredSidearmId;
        m_matchSettings.startingMeleeId = m_profile.preferredMeleeId;
        m_matchSettings.operatorId = eqOp->id;
        m_matchSettings.operatorSkinIndex = eqOp->skinIndex;
        m_matchSettings.operatorMaxHealth = eqOp->maxHealth;
        m_matchSettings.operatorMaxArmor = eqOp->maxArmor;
        m_matchSettings.operatorSpeedMult = eqOp->speedMult;
        m_matchSettings.operatorReloadMult = eqOp->reloadMult;
        m_matchSettings.operatorCreditMult = eqOp->creditMult;
        m_matchSettings.operatorHeadshotMult = eqOp->headshotBonusMult;
        m_matchSettings.operatorAbility = static_cast<uint8_t>(eqOp->ability);
        m_matchSettings.operatorAbilityCooldown = eqOp->abilityCooldownSec;
        m_matchSettings.operatorReviveSpeedMult = eqOp->reviveSpeedMult;
        m_matchSettings.operatorSuppressionResistMult = eqOp->suppressionResistMult;
        m_matchSettings.operatorHazardImmune = eqOp->hazardImmune;
        m_matchSettings.operatorBlastResistMult = eqOp->blastResistMult;
        m_matchSettings.operatorSilentMovement = eqOp->silentMovement;
        m_matchSettings.operatorGadgetDamageMult = eqOp->gadgetDamageMult;
        m_previewWeaponId = m_matchSettings.startingWeaponId;
        m_previewOperatorId = eqOp->id;
        m_matchSettings.attachments.opticId = m_profile.equippedOpticId;
        m_matchSettings.attachments.barrelId = m_profile.equippedBarrelId;
        m_matchSettings.attachments.magazineId = m_profile.equippedMagazineId;
        m_matchSettings.attachments.gripId = m_profile.equippedGripId;
        m_matchSettings.attachments.laserId = m_profile.equippedLaserId;
        m_matchSettings.attachments.ammoId = m_profile.equippedAmmoId;
        m_matchSettings.perkMask = gameplay::progression::ResolveTacticalPerkMask(
            m_profile.equippedPerk1, m_profile.equippedPerk2);
        m_matchSettings.mutatorPlaylistId = m_profile.preferredMutatorId;
        m_matchSettings.mutatorFlags = m_profile.customMutatorFlags;
        if (const auto* pl = m_mutatorDb.Find(m_matchSettings.mutatorPlaylistId)) {
            m_matchSettings.mutatorFlags = pl->flags;
            m_matchSettings.mutatorGravityScale = pl->gravityScale;
            m_matchSettings.mutatorDamageScale = pl->damageScale;
            m_matchSettings.mutatorSpeedScale = pl->speedScale;
        }
        m_matchSettings.botCount = m_profile.preferredBotCount;
        m_matchSettings.botDifficulty = static_cast<gameplay::ai::BotDifficulty>(
            std::min<uint8_t>(3, m_profile.preferredDifficulty));

        auto mapperSettings = m_actionMapper.GetSettings();
        mapperSettings.mouseSensitivity = m_profile.mouseSensitivity;
        mapperSettings.gyroSensitivity = m_profile.gyroSensitivity;
        mapperSettings.touchLookSensitivity = m_profile.touchLookSensitivity;
        mapperSettings.gyroEnabled = m_profile.gyroEnabled;
        mapperSettings.gyroAdsOnly = m_profile.gyroAdsOnly;
        mapperSettings.keyBindings = engine::input::InputActionMapper::DefaultKeyBindings();
        for (size_t i = 0; i < static_cast<size_t>(engine::input::BindableAction::Count); ++i) {
            const auto act = static_cast<engine::input::BindableAction>(i);
            const auto it = m_profile.keyBindings.find(engine::input::InputActionMapper::ActionConfigKey(act));
            if (it != m_profile.keyBindings.end() && it->second > 0 && it->second < SDL_SCANCODE_COUNT) {
                mapperSettings.keyBindings[i] = it->second;
            }
        }
        m_actionMapper.SetSettings(mapperSettings);

        m_cameraRig.SetPerspective(m_profile.preferThirdPerson
            ? gameplay::player::CameraPerspective::ThirdPerson
            : gameplay::player::CameraPerspective::FirstPerson);

        m_freeFlyCamera.SetPerspective(60.0f, 0.05f, 500.0f);
        m_freeFlyCamera.SetPosition(glm::vec3(0.0f, 14.0f, 18.0f));
        m_freeFlyCamera.LookAt(glm::vec3(0.0f, 0.0f, 0.0f));

        m_bootStage = BootStage::Map;
        m_bootProgress = 0.20f;
        m_bootStatus = "LOADING TACTICAL ARENA...";
        return false;
    }
    case BootStage::Map: {
        std::string initialMap = m_profile.preferredMapPath.empty() ? m_bootMapPath : m_profile.preferredMapPath;
        if (const auto* arDef = m_arenaCatalog.FindByPath(initialMap);
            arDef && arDef->mapPath == initialMap && !arDef->IsUnlocked(m_profile.offlineXp)) {
            initialMap = m_bootMapPath;
            m_profile.preferredMapPath = m_bootMapPath;
        }
        if (!LoadSelectedMap(initialMap)) {
            if (initialMap != m_bootMapPath) {
                LoadSelectedMap(m_bootMapPath);
            }
        }
        m_bootStage = BootStage::Viewmodel;
        m_bootProgress = 0.36f;
        m_bootStatus = "PREPARING FIRST-PERSON ARMORY...";
        return false;
    }
    case BootStage::Viewmodel: {
        std::string wepPath;
        std::string opticPath;
        std::string barrelPath;
        if (const auto* wDef = m_weaponDb.Find(m_matchSettings.startingWeaponId)) {
            wepPath = wDef->modelPath;
        }
        if (const auto* oDef = m_attachmentDb.Find(m_matchSettings.attachments.opticId)) {
            opticPath = oDef->modelPath;
        }
        if (const auto* bDef = m_attachmentDb.Find(m_matchSettings.attachments.barrelId)) {
            barrelPath = bDef->modelPath;
        }
        m_viewmodel.InitEssential(wepPath, opticPath, barrelPath);
        m_assets.BeginStagedLoad(m_operatorDb);

        m_bootStage = BootStage::Assets;
        m_bootProgress = 0.46f;
        m_bootStatus = "DEPLOYING OPERATORS & GEAR...";
        return false;
    }
    case BootStage::Assets: {
        std::string subStatus;
        float subProgress = 1.0f;
        const bool more = m_assets.LoadNextStage(subStatus, subProgress);
        m_bootStatus = subStatus;
        m_bootProgress = 0.46f + subProgress * 0.46f;
        if (!more) {
            m_bootStage = BootStage::MatchStart;
            m_bootStatus = "INITIALIZING COMBAT SIMULATION...";
        }
        return false;
    }
    case BootStage::MatchStart: {
        StartNewMatch();
        m_bootStage = BootStage::Done;
        m_bootProgress = 1.0f;
        m_bootStatus = "DEPLOYMENT READY";
        m_bootComplete = true;
        return true;
    }
    case BootStage::Done:
    default:
        m_bootComplete = true;
        return true;
    }
}

void GameSession::RenderBootSplash(engine::renderer::Renderer& renderer, float frameDt) {
    m_splashAnimTime += std::max(0.0f, frameDt);
    m_splashDisplayProgress += (m_bootProgress - m_splashDisplayProgress) * std::min(1.0f, std::max(0.08f, frameDt * 10.0f));
    renderer.BeginSplashFrame();

    const ImGuiViewport* vp = ImGui::GetMainViewport();
    ImDrawList* bg = ImGui::GetBackgroundDrawList();
    const float w = vp->Size.x;
    const float h = vp->Size.y;
    const ImVec2 center(w * 0.5f, h * 0.5f);

    // Rich dark charcoal radial backdrop with subtle tactical grid
    bg->AddRectFilledMultiColor(
        ImVec2(0.0f, 0.0f), ImVec2(w, h),
        IM_COL32(8, 10, 15, 255), IM_COL32(13, 17, 25, 255),
        IM_COL32(9, 12, 18, 255), IM_COL32(6, 8, 12, 255));
    for (float gx = 0.0f; gx < w; gx += 64.0f) {
        bg->AddLine(ImVec2(gx, 0.0f), ImVec2(gx, h), IM_COL32(255, 255, 255, 7), 1.0f);
    }
    for (float gy = 0.0f; gy < h; gy += 64.0f) {
        bg->AddLine(ImVec2(0.0f, gy), ImVec2(w, gy), IM_COL32(255, 255, 255, 7), 1.0f);
    }

    const float panelW = std::min(640.0f, std::max(280.0f, w - 24.0f));
    const float panelH = std::min(310.0f, std::max(220.0f, h - 24.0f));
    const float sc = std::clamp(panelH / 310.0f, 0.72f, 1.0f);
    const ImVec2 pMin(center.x - panelW * 0.5f, center.y - panelH * 0.5f);
    const ImVec2 pMax(center.x + panelW * 0.5f, center.y + panelH * 0.5f);
    game::ui::widgets::DrawChamferedSlab(
        bg, pMin, pMax, 18.0f * sc, IM_COL32(14, 17, 24, 240), game::ui::widgets::kU32Amber);

    // Subtle pulsing emblem aura + crisp app icon
    const float pulse = 0.5f + 0.5f * std::sin(m_splashAnimTime * 4.2f);
    const ImVec2 iconCenter(center.x, pMin.y + 68.0f * sc);
    bg->AddCircle(iconCenter, 46.0f * sc + pulse * 4.0f, IM_COL32(245, 162, 46, 85), 32, 2.0f);
    if (bgfx::isValid(m_splashIconTex)) {
        const float halfIc = 38.0f * sc;
        bg->AddImage(
            static_cast<ImTextureID>(m_splashIconTex.idx + 1u),
            ImVec2(iconCenter.x - halfIc, iconCenter.y - halfIc),
            ImVec2(iconCenter.x + halfIc, iconCenter.y + halfIc));
    }

    if (ImFont* hf = game::ui::widgets::HeroFont()) {
        const char* title = "IRONLINE OPS";
        const float titleSz = 36.0f * sc;
        const ImVec2 ts = hf->CalcTextSizeA(titleSz, 1000.0f, -1.0f, title);
        game::ui::widgets::DrawCrispText(
            bg, hf, titleSz, ImVec2(center.x - ts.x * 0.5f, pMin.y + 124.0f * sc), IM_COL32(248, 250, 252, 255), title);
    } else {
        bg->AddText(ImVec2(center.x - 60.0f, pMin.y + 128.0f * sc), IM_COL32(248, 250, 252, 255), "IRONLINE OPS");
    }

    const char* sub = "3D TACTICAL ARENA  //  INITIALIZING SYSTEMS";
    ImFont* sf = game::ui::widgets::SubFont();
    const float subFontSz = 18.0f * sc;
    const ImVec2 ss = sf ? sf->CalcTextSizeA(subFontSz, 1000.0f, -1.0f, sub) : ImVec2(240.0f, 18.0f);
    game::ui::widgets::DrawCrispText(
        bg, sf, subFontSz, ImVec2(center.x - ss.x * 0.5f, pMin.y + 168.0f * sc), IM_COL32(148, 163, 184, 255), sub);

    // Tactical progress bar
    const float barW = std::max(140.0f, panelW - 56.0f);
    const float barH = 10.0f;
    const ImVec2 bMin(center.x - barW * 0.5f, pMin.y + 216.0f * sc);
    const ImVec2 bMax(center.x + barW * 0.5f, bMin.y + barH);
    bg->AddRectFilled(bMin, bMax, IM_COL32(30, 36, 48, 255), 3.0f);
    const float fillW = std::max(8.0f, barW * std::clamp(m_splashDisplayProgress, 0.0f, 1.0f));
    bg->AddRectFilledMultiColor(
        bMin, ImVec2(bMin.x + fillW, bMax.y),
        IM_COL32(245, 158, 11, 255), IM_COL32(251, 191, 36, 255),
        IM_COL32(251, 191, 36, 255), IM_COL32(245, 158, 11, 255));
    bg->AddRect(bMin, bMax, IM_COL32(255, 255, 255, 28), 3.0f);

    char pctBuf[32];
    std::snprintf(pctBuf, sizeof(pctBuf), "%3d%%", static_cast<int>(std::lround(std::clamp(m_splashDisplayProgress, 0.0f, 1.0f) * 100.0f)));
    game::ui::widgets::DrawCrispText(
        bg, sf, 14.0f, ImVec2(bMin.x, bMax.y + 12.0f), IM_COL32(203, 213, 225, 255), m_bootStatus.c_str());
    game::ui::widgets::DrawCrispText(
        bg, sf, 14.0f, ImVec2(bMax.x - 36.0f, bMax.y + 12.0f), game::ui::widgets::kU32Amber, pctBuf);

    renderer.EndFrame();
}

bool GameSession::Init(const std::string& mapConfigPath) {
    if (!BeginBoot(nullptr, mapConfigPath)) {
        return false;
    }
    while (!StepBoot()) {
        if (m_bootComplete) break;
    }
    return true;
}

gameplay::game_modes::IGameAuthority& GameSession::ActiveAuthority() {
    if (m_isOnline) return m_remoteMatch;
    return m_match;
}

const gameplay::game_modes::IGameAuthority& GameSession::ActiveAuthority() const {
    if (m_isOnline) return m_remoteMatch;
    return m_match;
}

bool GameSession::ConnectToServer(const std::string& host, uint16_t port) {
    if (!m_mapCpuModel) return false;
    m_match.Shutdown();
    auto transport = std::make_unique<engine::networking::ENetTransport>();
    const std::string activeName = (m_backend.Auth().authenticated && !m_backend.Auth().username.empty())
        ? m_backend.Auth().username
        : m_profile.playerName;
    const std::string activeToken = m_backend.Auth().authenticated ? m_backend.Auth().token : std::string{};
    const std::string startWeapon = m_matchSettings.startingWeaponId.empty()
        ? m_profile.preferredWeaponId
        : m_matchSettings.startingWeaponId;

    gameplay::game_modes::ClientJoinLoadout joinLoadout;
    joinLoadout.operatorId = m_matchSettings.operatorId;
    joinLoadout.skinIndex = m_matchSettings.operatorSkinIndex;
    joinLoadout.operatorSpeedMult = m_matchSettings.operatorSpeedMult;
    joinLoadout.attachments = m_matchSettings.attachments;
    joinLoadout.perkMask = m_matchSettings.perkMask;
    m_remoteMatch.SetWeaponDatabase(&m_weaponDb, &m_attachmentDb);
    m_remoteMatch.SetJoinLoadout(joinLoadout);
    m_remoteMatch.SetAudioEngine(&m_audio);
    m_remoteMatch.SetVoiceReceiveSettings(m_profile.voiceChatMode == 0, m_profile.voiceProximityEnabled);
    m_voiceCaptureAccum.clear();
    m_chatInputOpen = false;
    std::memset(m_chatInputBuf, 0, sizeof(m_chatInputBuf));
    if (m_profile.voiceChatMode != 0 && !m_voiceCaptureInitAttempted) {
        m_voiceCaptureInitAttempted = true;
        m_audio.InitVoiceCapture();
    }

    if (!m_remoteMatch.Connect(
            host, port, activeName, startWeapon,
            m_mapConfig, *m_mapCpuModel, std::move(transport), activeToken)) {
        StartNewMatch();
        return false;
    }
    m_isOnline = true;
    m_matchStatsRecorded = false;
    m_lastMatchRewards = gameplay::progression::PostMatchRewardBreakdown{};
    m_lastMatchPotg = gameplay::game_modes::PlayOfTheGameMeta{};
    m_drillResultRecorded = false;
    m_offlineChatHistory.clear();
    m_chatInputOpen = false;
    std::memset(m_chatInputBuf, 0, sizeof(m_chatInputBuf));
    m_killcamActive = false;
    m_killcamRemainingSec = 0.0f;
    m_killcamSkipped = false;
    m_spectatingActive = false;
    m_spectateActorId = 0;
    m_spectatingName.clear();
    m_killcamKillerName.clear();
    m_vfx.Clear();
    m_openedMenuFromTitle = false;
    m_uiScreen = UiScreen::InGame;
    m_requestMouseCapture = true;
    m_simClock.Reset();
    return true;
}

void GameSession::DisconnectFromServer() {
    if (m_isOnline) {
        m_remoteMatch.Disconnect();
        m_isOnline = false;
    }
}

bool GameSession::StartNewMatch() {
    FlushUnfinishedMatchStats();
    DisconnectFromServer();
    m_editorPhysics.Shutdown();
    if (!m_mapCpuModel) {
        return false;
    }
    const auto* modeDef = m_modeDb.Find(m_matchSettings.modeId);
    if (!modeDef && !m_modeDb.All().empty()) {
        modeDef = &m_modeDb.All().front();
    }
    if (!modeDef) {
        return false;
    }

    m_matchStatsRecorded = false;
    m_lastMatchRewards = gameplay::progression::PostMatchRewardBreakdown{};
    m_lastMatchPotg = gameplay::game_modes::PlayOfTheGameMeta{};
    m_drillResultRecorded = false;
    m_offlineChatHistory.clear();
    m_chatInputOpen = false;
    std::memset(m_chatInputBuf, 0, sizeof(m_chatInputBuf));
    m_killcamActive = false;
    m_killcamRemainingSec = 0.0f;
    m_killcamSkipped = false;
    m_spectatingActive = false;
    m_spectateActorId = 0;
    m_spectatingName.clear();
    m_killcamKillerName.clear();
    m_vfx.Clear();
    m_openedMenuFromTitle = false;
    m_uiScreen = UiScreen::InGame;
    m_requestMouseCapture = true;
    m_simClock.Reset();
    m_matchSettings.throwableDb = &m_throwableDb;

    if (m_match.Init(m_matchSettings, m_mapConfig, *m_mapCpuModel, *modeDef, m_weaponDb, &m_attachmentDb)) {
        m_audio.Play2D("audio/vo/vo_ready.wav", engine::audio::AudioBus::UI, 0.72f);
        return true;
    }
    return false;
}

bool GameSession::StartFiringRange() {
    if (m_matchSettings.modeId != "firing_range") {
        m_savedPreRangeModeId = m_matchSettings.modeId;
        m_savedPreRangeBotCount = m_matchSettings.botCount;
    }
    m_matchSettings.modeId = "firing_range";
    m_matchSettings.botCount = 0;
    if (m_matchSettings.mapConfigPath != "maps/training_compound.json") {
        LoadSelectedMap("maps/training_compound.json");
    }
    return StartNewMatch();
}

void GameSession::Shutdown(engine::renderer::Renderer* renderer) {
    FlushUnfinishedMatchStats();
    gameplay::progression::LocalProfileStore::Save(m_profile);
    m_backend.Shutdown();
    DisconnectFromServer();
    m_match.Shutdown();
    m_editorPhysics.Shutdown();
    m_lanScanner.Stop();
    m_actionMapper.Gamepad().Shutdown();
    m_mobileInput.ShutdownSensors();
    m_audio.Shutdown();
    if (renderer) {
        renderer->DestroyTexture(m_splashIconTex);
    }
    m_arenaModel.Destroy();
    m_assets.DestroyAll();
    m_viewmodel.Shutdown();
    m_vfx.Shutdown();
}


} // namespace game
