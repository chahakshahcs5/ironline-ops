#include "vfx/MatchVfxDispatcher.hpp"

#include <algorithm>
#include <glm/glm.hpp>

namespace game::vfx {

void MatchVfxDispatcher::Dispatch(
    gameplay::game_modes::IGameAuthority& auth,
    const gameplay::game_modes::MatchWorldView& worldView,
    engine::renderer::VfxRenderer& vfx,
    const gameplay::player::FirstPersonViewmodel& viewmodel,
    const gameplay::player::PlayerCameraRig& cameraRig,
    const gameplay::weapons::EquippedAttachments& attachments,
    const engine::renderer::Camera& activeCamera,
    bool freeFlyMode) {
    const bool fpMuzzle =
        !freeFlyMode &&
        cameraRig.Perspective() == gameplay::player::CameraPerspective::FirstPerson;

    for (const auto& ev : auth.DrainVfxEvents()) {
        glm::vec3 localMuzzle = ev.start;
        glm::vec3 localEject = ev.start;
        if (ev.isLocal && fpMuzzle) {
            auto cat = gameplay::weapons::WeaponCategory::AssaultRifle;
            std::string wepModelPath;
            if (worldView.local.valid) {
                cat = worldView.local.weaponCategory;
                wepModelPath = worldView.local.weaponModelPath;
            }
            const bool hasSupp = !attachments.barrelId.empty() &&
                                 attachments.barrelId != "barrel_none";
            localMuzzle = viewmodel.ComputeMuzzleWorldPos(activeCamera, cat, wepModelPath, hasSupp);
            localEject = viewmodel.ComputeEjectWorldPos(activeCamera, cat);
        }

        const uint8_t catU8 = static_cast<uint8_t>(ev.weaponCategory);
        switch (ev.type) {
        case gameplay::game_modes::GameplayVfxType::BulletTracer:
            if (ev.weaponCategory == gameplay::weapons::WeaponCategory::Melee) {
                vfx.SpawnMeleeSlash(ev.isLocal ? localMuzzle : ev.start, activeCamera.Right(), activeCamera.Forward());
            } else {
                glm::vec4 tracerCol = ev.isLocal
                    ? (ev.headshot ? glm::vec4(1.0f, 0.48f, 0.16f, 1.0f) : glm::vec4(1.0f, 0.82f, 0.36f, 1.0f))
                    : glm::vec4(1.0f, 0.36f, 0.18f, 1.0f);
                if (ev.ammoKind == 1) {
                    tracerCol = glm::vec4(0.45f, 0.84f, 1.00f, 1.0f); // Armor-Piercing blue-white
                } else if (ev.ammoKind == 2) {
                    tracerCol = glm::vec4(1.00f, 0.34f, 0.10f, 1.0f); // Incendiary orange trail
                } else if (ev.ammoKind == 3) {
                    tracerCol = glm::vec4(0.62f, 0.68f, 0.82f, 0.55f); // Subsonic dim low-signature
                }
                vfx.SpawnTracer(
                    ev.isLocal ? localMuzzle : ev.start,
                    ev.end,
                    tracerCol,
                    ev.radius > 10.0f ? ev.radius : 120.0f,
                    catU8);
            }
            break;
        case gameplay::game_modes::GameplayVfxType::MuzzleFlash:
            vfx.SpawnMuzzleFlash(
                ev.isLocal ? localMuzzle : ev.start,
                ev.end,
                ev.silenced,
                ev.isLocal ? 1.05f : 1.25f,
                catU8,
                ev.isLocal && fpMuzzle);
            break;
        case gameplay::game_modes::GameplayVfxType::ShellCasing:
            if (ev.isLocal && fpMuzzle) {
                vfx.SpawnShellCasing(localEject, activeCamera.Right(), activeCamera.Up());
            } else if (!ev.isLocal) {
                const glm::vec3 fwd = glm::normalize(ev.end + glm::vec3(0.0f, 0.0f, 1e-4f));
                const glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0.0f, 1.0f, 0.0f)));
                vfx.SpawnShellCasing(ev.start, right, glm::vec3(0.0f, 1.0f, 0.0f));
            }
            break;
        case gameplay::game_modes::GameplayVfxType::ImpactSpark: {
            const auto surf = static_cast<engine::renderer::ImpactSurface>(std::min<uint8_t>(ev.surfaceType, 5));
            vfx.SpawnImpact(ev.start, ev.end, ev.incomingDir, surf, ev.radius);
            break;
        }
        case gameplay::game_modes::GameplayVfxType::Explosion:
            if (ev.ammoKind == 10u) {
                vfx.SpawnEmpBurst(ev.start, ev.radius);
            } else {
                vfx.SpawnExplosion(ev.start, ev.radius, 0.55f);
            }
            break;
        case gameplay::game_modes::GameplayVfxType::SmokePlume:
            if (ev.ammoKind == 9u) {
                vfx.SpawnSmokePlume(ev.start, ev.radius, 2.2f, glm::vec4(0.32f, 0.92f, 0.44f, 0.72f), true);
            } else {
                vfx.SpawnSmokePlume(ev.start, ev.radius, 3.2f);
            }
            break;
        case gameplay::game_modes::GameplayVfxType::FlashBurst:
            vfx.SpawnFlashBurst(ev.start);
            break;
        case gameplay::game_modes::GameplayVfxType::FirePool:
            vfx.SpawnFirePool(ev.start, ev.radius, 1.3f);
            break;
        case gameplay::game_modes::GameplayVfxType::Ricochet:
            vfx.SpawnRicochet(ev.start, ev.end);
            break;
        case gameplay::game_modes::GameplayVfxType::BloodMist:
            vfx.SpawnBloodMist(ev.start, ev.end, ev.headshot);
            break;
        }
    }
}

} // namespace game::vfx
