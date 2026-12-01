#include "audio/MatchAudioDispatcher.hpp"
#include "engine/physics/PhysicsLayers.hpp"

#include <algorithm>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

namespace game::audio {
namespace {

std::string WavVariant(const char* prefix, uint32_t count, uint32_t seq) {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "audio/%s_%u.wav", prefix, (seq * 37u) % std::max(1u, count));
    return std::string(buf);
}

std::string ResolveShotClip(const gameplay::game_modes::GameplayAudioEvent& ev, uint32_t seq) {
    using Cat = gameplay::weapons::WeaponCategory;
    if (ev.surfaceType == 2u) {
        return "audio/shot_crossbow.wav";
    }
    if (ev.silenced) {
        switch (ev.weaponCategory) {
        case Cat::Pistol:      return WavVariant("shot_silenced_pistol", 2u, seq);
        case Cat::SMG:         return WavVariant("shot_silenced_smg", 2u, seq);
        case Cat::SniperRifle: return WavVariant("shot_silenced_sniper", 2u, seq);
        default:               return WavVariant("shot_silenced_rifle", 2u, seq);
        }
    }
    if (ev.surfaceType == 1u) return WavVariant("shot_50bmg", 3u, seq);
    if (ev.surfaceType == 3u) return WavVariant("shot_deagle", 3u, seq);
    if (ev.surfaceType == 4u) return WavVariant("shot_autoshotgun", 3u, seq);
    if (ev.surfaceType == 7u) return WavVariant("shot_ak", 3u, seq);
    if (ev.surfaceType == 8u) return WavVariant("shot_revolver", 3u, seq);

    switch (ev.weaponCategory) {
    case Cat::Pistol:      return WavVariant("shot_pistol", 3u, seq);
    case Cat::SMG:         return WavVariant("shot_smg", 3u, seq);
    case Cat::LMG:         return WavVariant("shot_lmg", 3u, seq);
    case Cat::Shotgun:     return WavVariant("shot_shotgun", 3u, seq);
    case Cat::SniperRifle: return WavVariant("shot_sniper", 3u, seq);
    case Cat::Launcher:    return "audio/shot_launcher.wav";
    default:               return WavVariant("shot_rifle", 3u, seq);
    }
}

std::string ResolveDistanceTailClip(const gameplay::game_modes::GameplayAudioEvent& ev, uint32_t seq) {
    using Cat = gameplay::weapons::WeaponCategory;
    if (ev.surfaceType == 1u || ev.weaponCategory == Cat::SniperRifle ||
        ev.weaponCategory == Cat::Shotgun || ev.weaponCategory == Cat::LMG ||
        ev.weaponCategory == Cat::Launcher) {
        return WavVariant("shot_dist_heavy", 2u, seq);
    }
    if (ev.weaponCategory == Cat::Pistol || ev.weaponCategory == Cat::SMG ||
        ev.surfaceType == 3u || ev.surfaceType == 8u) {
        return WavVariant("shot_dist_pistol", 2u, seq);
    }
    return WavVariant("shot_dist_rifle", 2u, seq);
}

} // namespace

void MatchAudioDispatcher::Dispatch(
    gameplay::game_modes::IGameAuthority& auth,
    const engine::physics::PhysicsWorld* physics,
    engine::audio::AudioEngine& audio,
    const engine::renderer::Camera& listenerCam) {
    audio.SetListener(listenerCam.Position(), listenerCam.Forward(), listenerCam.Up());

    auto nextPitchJitter = [&](float halfRange) {
        const float u = static_cast<float>((++m_seq * 73u) % 100u) * 0.02f - 1.0f;
        return 1.0f + u * halfRange;
    };

    // CC0 Kenney impact pack - several variants per surface so repeated
    // footsteps and bullet impacts do not sound like the same sample.
    static thread_local std::string variantPath;
    auto kenneyVariant = [&](const char* base, uint32_t count) -> const char* {
        char buf[160];
        std::snprintf(buf, sizeof(buf), "audio/cc0/kenney/%s_%03u.ogg",
            base, (m_seq * 37u) % std::max(1u, count));
        variantPath = buf;
        return variantPath.c_str();
    };

    auto computeAcousticParams = [&](const glm::vec3& pos, float& outGainMult, float& outLpfHz, float& outDist, bool useSpeedDelay, uint32_t& outDelayMs) {
        const glm::vec3 delta = pos - listenerCam.Position();
        outDist = glm::length(delta);
        outGainMult = 1.0f;
        outLpfHz = 0.0f;
        outDelayMs = 0u;
        bool occluded = false;
        if (outDist > 1.8f && physics != nullptr) {
            const auto hit = physics->Raycast(
                listenerCam.Position(), delta / outDist, outDist - 0.5f,
                (1u << engine::physics::Layers::StaticWorld));
            occluded = hit.hit;
        }
        if (occluded) {
            outGainMult = 0.44f;
            outLpfHz = 820.0f;
        } else if (outDist > 44.0f) {
            outLpfHz = 1750.0f;
        } else if (outDist > 22.0f) {
            outLpfHz = 3600.0f;
        }
        if (useSpeedDelay && outDist > 12.0f) {
            outDelayMs = static_cast<uint32_t>(std::min(220.0f, (outDist - 8.0f) * (1000.0f / 343.0f)));
        }
    };

    auto play3DOccluded = [&](
        const std::string& clip,
        const glm::vec3& pos,
        float baseGain,
        float basePitch,
        float maxDist = 64.0f,
        float rolloff = 1.15f,
        bool useSpeedDelay = false,
        uint32_t extraDelayMs = 0u,
        float minDistance = 2.8f) {
        float gainMult = 1.0f;
        float lpfHz = 0.0f;
        float dist = 0.0f;
        uint32_t delayMs = 0u;
        computeAcousticParams(pos, gainMult, lpfHz, dist, useSpeedDelay, delayMs);
        audio.Play3D(clip, pos, engine::audio::AudioBus::Effects, baseGain * gainMult, basePitch, lpfHz, delayMs + extraDelayMs, maxDist, rolloff, minDistance);
    };

    auto resolveCaliberImpactScaling = [](gameplay::weapons::WeaponCategory cat, float& outGainMult, float& outPitchMult, bool& outHeavySpall) {
        using Cat = gameplay::weapons::WeaponCategory;
        outHeavySpall = false;
        switch (cat) {
        case Cat::SniperRifle:
        case Cat::Launcher:
            outGainMult = 1.38f;
            outPitchMult = 0.85f;
            outHeavySpall = true;
            break;
        case Cat::Shotgun:
        case Cat::LMG:
            outGainMult = 1.24f;
            outPitchMult = 0.92f;
            outHeavySpall = true;
            break;
        case Cat::AssaultRifle:
            outGainMult = 1.10f;
            outPitchMult = 0.98f;
            outHeavySpall = true;
            break;
        case Cat::Melee:
            outGainMult = 0.95f;
            outPitchMult = 0.96f;
            break;
        default: // Pistol / SMG
            outGainMult = 0.96f;
            outPitchMult = 1.07f;
            break;
        }
    };

    for (const auto& ev : auth.DrainAudioEvents()) {
        switch (ev.type) {
        case gameplay::game_modes::GameplayAudioEventType::Shot: {
            const std::string clip = ResolveShotClip(ev, m_seq);
            const float pitch = nextPitchJitter(0.03f);
            if (ev.isLocal) {
                const float gain = ev.silenced ? 0.64f : 0.92f;
                audio.Play2D(clip, engine::audio::AudioBus::Effects, gain, pitch);
            } else {
                const bool heavyOrSniper = (ev.surfaceType == 1u ||
                    ev.weaponCategory == gameplay::weapons::WeaponCategory::SniperRifle ||
                    ev.weaponCategory == gameplay::weapons::WeaponCategory::Shotgun ||
                    ev.weaponCategory == gameplay::weapons::WeaponCategory::LMG ||
                    ev.weaponCategory == gameplay::weapons::WeaponCategory::Launcher);
                const float gain = ev.silenced ? 0.56f : (heavyOrSniper ? 0.96f : 0.90f);
                const float maxDist = ev.silenced ? 36.0f : (heavyOrSniper ? 168.0f : 124.0f);
                const float rolloff = ev.silenced ? 1.65f : 0.86f;
                float gainMult = 1.0f;
                float lpfHz = 0.0f;
                float dist = 0.0f;
                uint32_t delayMs = 0u;
                computeAcousticParams(ev.position, gainMult, lpfHz, dist, true, delayMs);
                audio.Play3D(clip, ev.position, engine::audio::AudioBus::Effects, gain * gainMult, pitch, lpfHz, delayMs, maxDist, rolloff);
                if (!ev.silenced && ev.surfaceType != 2u && dist > 14.0f) {
                    const std::string tailClip = ResolveDistanceTailClip(ev, m_seq);
                    const float tailGain = (lpfHz > 0.0f && lpfHz <= 1250.0f) ? 0.42f : 0.64f;
                    audio.Play3D(tailClip, ev.position, engine::audio::AudioBus::Effects, tailGain * gainMult, pitch, std::max(lpfHz, 1750.0f), delayMs + 28u, 185.0f, 0.72f);
                }
            }
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::Footstep: {
            const char* footClip = kenneyVariant("footstep_concrete", 4);
            if (ev.surfaceType == 1) footClip = "audio/footstep_metal.wav";
            else if (ev.surfaceType == 2) footClip = kenneyVariant("footstep_wood", 4);
            else if (ev.surfaceType == 3) footClip = "audio/footstep_sand.wav";
            const float pitch = nextPitchJitter(0.10f);
            if (ev.isLocal) audio.Play2D(footClip, engine::audio::AudioBus::Effects, 0.36f, pitch);
            else play3DOccluded(footClip, ev.position, 0.46f, pitch);
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::Jump: {
            const float pitch = nextPitchJitter(0.08f);
            if (ev.isLocal) audio.Play2D("audio/jump_effort.wav", engine::audio::AudioBus::Effects, 0.42f, pitch);
            else play3DOccluded("audio/jump_effort.wav", ev.position, 0.36f, pitch);
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::Reload: {
            const char* relClip = "audio/reload.wav";
            if (ev.weaponCategory == gameplay::weapons::WeaponCategory::Launcher) {
                relClip = "audio/reload_launcher.wav";
            } else if (ev.weaponCategory == gameplay::weapons::WeaponCategory::SniperRifle && ev.surfaceType != 2u) {
                relClip = "audio/reload_sniper.wav";
            } else if (ev.weaponCategory == gameplay::weapons::WeaponCategory::Pistol) {
                relClip = "audio/reload_pistol.wav";
            }
            audio.Play2D(relClip, engine::audio::AudioBus::Effects, 0.65f);
            if (ev.isLocal) {
                audio.Play2D("audio/vo/vo_reloading.wav", engine::audio::AudioBus::UI, 0.50f);
            }
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::Hitmarker:
            audio.Play2D(WavVariant("hitmarker", 3u, m_seq), engine::audio::AudioBus::UI, 0.78f, nextPitchJitter(0.035f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::Headshot:
            audio.Play2D(WavVariant("headshot", 3u, m_seq), engine::audio::AudioBus::UI, 0.92f, nextPitchJitter(0.025f));
            break;
            if (ev.isLocal) {
                audio.Play2D("audio/vo/vo_target_down.wav", engine::audio::AudioBus::UI, 0.48f);
            }
            break;
        case gameplay::game_modes::GameplayAudioEventType::ArmorHit:
            audio.Play2D(WavVariant("armor_hit", 3u, m_seq), engine::audio::AudioBus::UI, 0.82f, nextPitchJitter(0.04f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::ArmorBreak:
            audio.Play2D(WavVariant("armor_break", 2u, m_seq), engine::audio::AudioBus::Effects, 0.92f, nextPitchJitter(0.03f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::MeleeSlash: {
            const char* mClip = (ev.surfaceType == 6u)
                ? "audio/zombie_groan.wav"
                : ((ev.surfaceType == 5u) ? "audio/melee_katana.wav" : "audio/melee_slash.wav");
            if (ev.isLocal) audio.Play2D(mClip, engine::audio::AudioBus::Effects, 0.75f, nextPitchJitter(0.08f));
            else play3DOccluded(mClip, ev.position, 0.82f, nextPitchJitter(0.08f));
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::PinPull:
            audio.Play2D("audio/pin_pull.wav", engine::audio::AudioBus::Effects, 0.65f);
            if (ev.isLocal) {
                audio.Play2D("audio/vo/vo_frag_out.wav", engine::audio::AudioBus::UI, 0.52f);
            }
            break;
        case gameplay::game_modes::GameplayAudioEventType::SmokeDeploy:
            play3DOccluded("audio/smoke_hiss.wav", ev.position, 0.90f, 1.0f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Flashbang:
            play3DOccluded("audio/flashbang.wav", ev.position, 0.95f, 1.0f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Incendiary:
            play3DOccluded("audio/incendiary.wav", ev.position, 0.90f, 1.0f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Pickup:
            audio.Play2D("audio/pickup.wav", engine::audio::AudioBus::UI, 0.75f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Buy:
            audio.Play2D("audio/buy_purchase.wav", engine::audio::AudioBus::UI, 0.78f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Explosion:
            play3DOccluded("audio/explosion.wav", ev.position, 1.0f, nextPitchJitter(0.06f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::Slide:
            if (ev.isLocal) audio.Play2D("audio/slide_whoosh.wav", engine::audio::AudioBus::Effects, 0.62f, nextPitchJitter(0.06f));
            else play3DOccluded("audio/slide_whoosh.wav", ev.position, 0.55f, nextPitchJitter(0.06f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::Land:
            if (ev.isLocal) audio.Play2D("audio/land_thud.wav", engine::audio::AudioBus::Effects, 0.65f, nextPitchJitter(0.07f));
            else play3DOccluded("audio/land_thud.wav", ev.position, 0.60f, nextPitchJitter(0.07f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::Ricochet: {
            float calGain = 1.0f;
            float calPitch = 1.0f;
            bool heavySpall = false;
            resolveCaliberImpactScaling(ev.weaponCategory, calGain, calPitch, heavySpall);
            const float localBoost = ev.isLocal ? 1.12f : 1.0f;
            const float minDist = ev.isLocal ? 9.0f : 7.5f;
            play3DOccluded(WavVariant("ricochet", 4u, m_seq), ev.position, std::min(1.0f, 0.84f * calGain * localBoost), nextPitchJitter(0.08f) * calPitch, 74.0f, 0.60f, false, 0u, minDist);
            const char* pingClip = (ev.surfaceType == 1u) ? "impact_metal" : "impact_concrete";
            play3DOccluded(WavVariant(pingClip, 4u, m_seq + 1u), ev.position, 0.42f * localBoost, nextPitchJitter(0.08f) * calPitch, 68.0f, 0.65f, false, 0u, minDist);
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::ShellClink: {
            const uint32_t bounceDelayMs = 235u + ((m_seq * 47u) % 90u);
            const std::string shellClip = WavVariant("shell_clink", 3u, m_seq);
            if (ev.isLocal) {
                audio.Play2D(shellClip, engine::audio::AudioBus::Effects, 0.28f, nextPitchJitter(0.10f), bounceDelayMs);
            } else {
                audio.Play3D(shellClip, ev.position, engine::audio::AudioBus::Effects, 0.24f, nextPitchJitter(0.10f), 0.0f, bounceDelayMs, 14.0f, 1.45f);
            }
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::BombBeep:
            play3DOccluded("audio/bomb_beep.wav", ev.position, 0.78f, 1.0f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::BombPlanted:
            audio.Play2D("audio/bomb_planted.wav", engine::audio::AudioBus::UI, 0.90f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::BombDefused:
            audio.Play2D("audio/bomb_defused.wav", engine::audio::AudioBus::UI, 0.92f);
            audio.Play2D("audio/vo/vo_objective_achieved.wav", engine::audio::AudioBus::UI, 0.65f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::UavSweep:
            audio.Play2D("audio/uav_ping.wav", engine::audio::AudioBus::UI, 0.85f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::ScorestreakReady:
            audio.Play2D("audio/killstreak_ready.wav", engine::audio::AudioBus::UI, 0.88f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::Ping:
            audio.Play2D("audio/ping_marker.wav", engine::audio::AudioBus::UI, 0.82f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::WaveStart:
            audio.Play2D("audio/wave_start.wav", engine::audio::AudioBus::UI, 0.90f);
            audio.Play2D(
                (ev.surfaceType == 2u) ? "audio/vo/vo_final_round.wav" : "audio/vo/vo_go.wav",
                engine::audio::AudioBus::UI, 0.65f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::DryFire:
            audio.Play2D("audio/dry_fire.wav", engine::audio::AudioBus::Effects, 0.65f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::ImpactConcrete: {
            float calGain = 1.0f;
            float calPitch = 1.0f;
            bool heavySpall = false;
            resolveCaliberImpactScaling(ev.weaponCategory, calGain, calPitch, heavySpall);
            const char* surfPrefix = "impact_concrete";
            float impactGain = 0.88f;
            if (ev.surfaceType == 2u) {
                surfPrefix = "impact_wood";
                impactGain = 0.86f;
            } else if (ev.surfaceType == 3u) {
                surfPrefix = "impact_sand";
                impactGain = 0.82f;
            }
            const float localBoost = ev.isLocal ? 1.16f : 1.0f;
            const float minDist = ev.isLocal ? 9.5f : 7.5f;
            const float rolloff = ev.isLocal ? 0.56f : 0.65f;
            play3DOccluded(WavVariant(surfPrefix, 4u, m_seq), ev.position, std::min(1.15f, impactGain * calGain * localBoost), nextPitchJitter(0.08f) * calPitch, 78.0f, rolloff, false, 0u, minDist);
            if (heavySpall && ev.surfaceType == 0u) {
                play3DOccluded(WavVariant("impact_concrete", 4u, m_seq + 2u), ev.position, 0.34f * calGain, nextPitchJitter(0.10f) * 1.18f, 64.0f, 0.72f, false, 18u, 7.0f);
            }
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::ImpactMetal: {
            float calGain = 1.0f;
            float calPitch = 1.0f;
            bool heavySpall = false;
            resolveCaliberImpactScaling(ev.weaponCategory, calGain, calPitch, heavySpall);
            const float localBoost = ev.isLocal ? 1.16f : 1.0f;
            const float minDist = ev.isLocal ? 9.5f : 7.8f;
            const float rolloff = ev.isLocal ? 0.56f : 0.64f;
            play3DOccluded(WavVariant("impact_metal", 4u, m_seq), ev.position, std::min(1.15f, 0.92f * calGain * localBoost), nextPitchJitter(0.07f) * calPitch, 82.0f, rolloff, false, 0u, minDist);
            if (heavySpall) {
                play3DOccluded(WavVariant("ricochet", 4u, m_seq + 1u), ev.position, 0.28f * calGain, nextPitchJitter(0.06f) * 1.12f, 64.0f, 0.72f, false, 10u, 7.0f);
            }
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::ImpactFlesh: {
            float calGain = 1.0f;
            float calPitch = 1.0f;
            bool heavySpall = false;
            resolveCaliberImpactScaling(ev.weaponCategory, calGain, calPitch, heavySpall);
            const float localBoost = ev.isLocal ? 1.15f : 1.0f;
            const float minDist = ev.isLocal ? 8.5f : 6.8f;
            play3DOccluded(WavVariant("impact_flesh", 4u, m_seq), ev.position, std::min(1.10f, 0.88f * calGain * localBoost), nextPitchJitter(0.07f) * calPitch, 62.0f, 0.68f, false, 0u, minDist);
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::BulletWhiz: {
            const std::string whizClip = ev.silenced ? WavVariant("bullet_whiz_sub", 2u, m_seq) : WavVariant("bullet_whiz", 4u, m_seq);
            const float whizGain = ev.silenced ? 0.56f : 0.90f;
            play3DOccluded(whizClip, ev.position, whizGain, nextPitchJitter(0.09f), 18.0f, 1.35f);
            break;
        }
        case gameplay::game_modes::GameplayAudioEventType::GrenadeBounce:
            play3DOccluded("audio/grenade_bounce.wav", ev.position, 0.65f, nextPitchJitter(0.12f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::EmpPulse:
            play3DOccluded("audio/emp_pulse.wav", ev.position, 0.88f, nextPitchJitter(0.08f));
            break;
        case gameplay::game_modes::GameplayAudioEventType::JammerHum:
            play3DOccluded("audio/jammer_hum.wav", ev.position, 0.48f, 1.0f);
            break;
        case gameplay::game_modes::GameplayAudioEventType::DoorMove:
            play3DOccluded(
                (ev.surfaceType == 1u) ? "audio/door_close.wav" : "audio/door_open.wav",
                ev.position, 0.72f, nextPitchJitter(0.08f));
            break;
        }
    }
}

} // namespace game::audio
