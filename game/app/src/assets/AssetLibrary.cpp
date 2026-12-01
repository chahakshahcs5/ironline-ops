#include "assets/AssetLibrary.hpp"
#include "engine/assets/GltfLoader.hpp"
#include "engine/assets/SkeletalAnimator.hpp"

#include <algorithm>
#include <atomic>
#include <future>
#include <initializer_list>
#include <mutex>
#include <thread>
#include <unordered_map>

namespace game::assets {

namespace {
void LoadModelInto(const char* path, engine::renderer::GpuModel& dst) {
    if (auto cpu = engine::assets::GltfLoader::LoadFromVfs(path)) {
        dst.Upload(*cpu);
    }
}

struct CpuLoadReq {
    const char* primary = nullptr;
    const char* fallback = nullptr;
    std::optional<engine::assets::ModelData> result;
};

void DecodeCpuReq(CpuLoadReq* r) {
    if (!r) return;
    if (r->primary) r->result = engine::assets::GltfLoader::LoadFromVfs(r->primary);
    if (!r->result.has_value() && r->fallback) {
        r->result = engine::assets::GltfLoader::LoadFromVfs(r->fallback);
    }
}

void ParallelDecodeBatch(std::vector<CpuLoadReq*>& reqs) {
    if (reqs.empty()) return;
#if defined(__EMSCRIPTEN__)
    for (auto* r : reqs) {
        DecodeCpuReq(r);
    }
#else
    const size_t n = reqs.size();
    const unsigned workers = std::min<unsigned>(6u, static_cast<unsigned>(n));
    std::atomic<size_t> next{0};
    std::vector<std::thread> pool;
    pool.reserve(workers);
    for (unsigned w = 0; w < workers; ++w) {
        pool.emplace_back([&]() {
            while (true) {
                const size_t i = next.fetch_add(1, std::memory_order_relaxed);
                if (i >= n) break;
                DecodeCpuReq(reqs[i]);
            }
        });
    }
    for (auto& t : pool) t.join();
#endif
}

void FinishCharacterRig(
    CharacterRigAsset& rig,
    const gameplay::player::OperatorDefinition& op,
    std::optional<engine::assets::ModelData>&& preloaded) {
    rig.operatorId = op.id;
    rig.facesPositiveZ = op.facesPositiveZ;
    rig.tintColor = op.tintColor;
    rig.cpu = preloaded.has_value() ? std::move(preloaded) : engine::assets::GltfLoader::LoadFromVfs(op.modelPath);
    if (rig.cpu) {
        rig.gpu.Upload(*rig.cpu);
        auto findFirstClip = [&](std::initializer_list<const char*> names) -> int32_t {
            for (const char* n : names) {
                const int32_t idx = engine::assets::SkeletalAnimator::FindClipIndex(*rig.cpu, n);
                if (idx >= 0) return idx;
            }
            return -1;
        };
        rig.idleClip = findFirstClip({"Idle_Shoot", "Idle_Gun", "Idle"});
        rig.walkClip = findFirstClip({"Walk_Shoot", "Walk_Gun", "Walk"});
        rig.runClip = findFirstClip({"Run_Shoot", "Run_Gun", "Run"});
        rig.duckClip = findFirstClip({"Duck", "Crouch"});
        rig.jumpClip = findFirstClip({"Jump_Idle", "Jump"});
        rig.meleeClip = findFirstClip({"Punch", "Melee"});
        rig.hitClip = findFirstClip({"HitReact", "Hit"});
        rig.deathClip = findFirstClip({"Death", "Die"});
        rig.rightHandNode = rig.cpu->rigCache.rightHand;
        if (rig.rightHandNode < 0) {
            rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(
                *rig.cpu, op.facesPositiveZ ? "Index1.R" : "RightHand");
            if (rig.rightHandNode < 0) rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(*rig.cpu, "Index1R");
            if (rig.rightHandNode < 0) rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(*rig.cpu, "LowerArmR");
            if (rig.rightHandNode < 0) rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(*rig.cpu, "RightHand");
            if (rig.rightHandNode < 0) rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(*rig.cpu, "Wrist.R");
            if (rig.rightHandNode < 0) rig.rightHandNode = engine::assets::SkeletalAnimator::FindNodeIndex(*rig.cpu, "Hand.R");
        }
        rig.leftHandNode = rig.cpu->rigCache.leftHand;
    }
    if (!rig.gpu.IsValid()) {
        LoadModelInto("models/characters/player_proxy.glb", rig.gpu);
    }
}

void LoadCharacterRig(
    CharacterRigAsset& rig,
    const gameplay::player::OperatorDefinition& op) {
    FinishCharacterRig(rig, op, std::nullopt);
}
} // namespace

void AssetLibrary::BeginStagedLoad(const gameplay::player::OperatorDatabase& operatorDb) {
    DestroyAll();
    m_pendingOperators = operatorDb.All();
    characterRigs.resize(m_pendingOperators.size());
    for (size_t i = 0; i < m_pendingOperators.size(); ++i) {
        operatorRigLookup[m_pendingOperators[i].id] = i;
    }
    m_stageIndex = 0;
    // Stages: N operators + 8 granular prop/enemy rig batches (~8-10 models each)
    m_totalStages = m_pendingOperators.size() + 8;
}

bool AssetLibrary::LoadNextStage(std::string& outStatus, float& outProgress) {
    if (m_totalStages == 0 || m_stageIndex >= m_totalStages) {
        outStatus = "READY FOR DEPLOYMENT";
        outProgress = 1.0f;
        return false;
    }

    const size_t opCount = m_pendingOperators.size();
    if (m_stageIndex < opCount) {
        const auto& op = m_pendingOperators[m_stageIndex];
        outStatus = "DEPLOYING OPERATOR: " + op.name;
        LoadCharacterRig(characterRigs[m_stageIndex], op);
    } else {
        const size_t propBatch = m_stageIndex - opCount;
        struct BatchItem { const char* p; const char* f; engine::renderer::GpuModel* dst; };
        std::vector<BatchItem> items;
        if (propBatch == 0) {
            outStatus = "LOADING ORDNANCE & PICKUPS...";
            items = {
                {"models/props/ammo_closed.glb", nullptr, &ammoBoxModel},
                {"models/props/healthpack.glb", nullptr, &medBoxModel},
                {"models/props/armor_plate_carrier.glb", "models/props/DamagedHelmet.glb", &helmetModel},
                {"models/props/cash_intel_case.glb", "models/props/metal_toolbox/metal_toolbox.gltf", &toolboxModel},
                {"models/props/overdrive_stim.glb", "models/props/metal_jerrycan_green/metal_jerrycan_green.gltf", &jerrycanModel},
                {"models/props/healthpack.glb", nullptr, &healthPackModel},
                {"models/props/ammo_closed.glb", nullptr, &ammoClosedModel},
                {"models/props/tactical_c4.glb", nullptr, &c4Model},
            };
        } else if (propBatch == 1) {
            outStatus = "STAGING TACTICAL THROWABLES & GADGETS...";
            items = {
                {"models/weapons/grenade_frag.glb",     "models/weapons/stick_grenade/stick_grenade.gltf", &grenadeFragModel},
                {"models/weapons/grenade_smoke.glb",    "models/weapons/stick_grenade/stick_grenade.gltf", &grenadeSmokeModel},
                {"models/weapons/grenade_flash.glb",    "models/weapons/stick_grenade/stick_grenade.gltf", &grenadeFlashModel},
                {"models/weapons/grenade_thermite.glb", "models/weapons/stick_grenade/stick_grenade.gltf", &grenadeThermiteModel},
                {"models/weapons/firearms/crossbow_bolt.glb", nullptr, &crossbowBoltModel},
                {"models/props/emp_canister.glb",             nullptr, &empCanisterModel},
                {"models/props/jammer_pod.glb",               nullptr, &jammerPodModel},
                {"models/props/trauma_station.glb",           nullptr, &traumaStationModel},
                {"models/props/recon_drone.glb",              "models/props/uav_drone.glb", &reconDroneModel},
            };
        } else if (propBatch == 2) {
            outStatus = "STAGING OBJECTIVES & DRONES...";
            items = {
                {"models/props/riot_shield_real.glb",   "models/props/tactical_riot_shield.glb", &riotShieldModel},
                {"models/props/flag_real.glb",          "models/props/tactical_flag.glb",        &flagModel},
                {"models/props/bomb_case_real.glb",     "models/props/tactical_bomb_case.glb",   &bombCaseModel},
                {"models/props/dropship_lander.glb",    nullptr, &dropshipLanderModel},
                {"models/props/supply_drop_real.glb",   "models/props/tactical_supply_drop.glb", &supplyDropModel},
                {"models/props/uav_drone.glb",          "models/props/tactical_drone.glb",       &droneModel},
                {"models/props/auto_turret.glb",        nullptr, &autoTurretModel},
                {"models/props/construction_barrier.glb", "models/props/barrier_strong.glb", &constructionBarrierModel},
                {"models/props/crate_scifi.glb",        "models/props/power_box.glb",      &trophyPodModel},
            };
        } else if (propBatch == 3) {
            outStatus = "DRESSING COVER & BARRIERS...";
            items = {
                {"models/props/concrete_road_barrier/concrete_road_barrier.glb", "models/props/barrier_strong.glb", &barrierA},
                {"models/props/concrete_road_barrier_02/concrete_road_barrier_02.glb", "models/props/barrier_strong.glb", &barrierB},
                {"models/props/barrier_strong.glb", nullptr, &barrierStrongModel},
                {"models/props/barrel_ph.glb", "models/props/barrel_03/barrel_03.gltf", &barrelModel},
                {"models/props/old_military_crate/old_military_crate.glb", "models/props/crate_closed.glb", &closedCrateModel},
                {"models/props/crate_tarp.glb", nullptr, &tarpCrateModel},
                {"models/props/streetlight_double.glb", nullptr, &streetlightModel},
                {"models/props/covered_car/covered_car.glb", nullptr, &coveredCarModel},
                {"models/props/industrial_storage_cart/industrial_storage_cart.glb", nullptr, &storageCartModel},
                {"models/props/suv.glb", nullptr, &suvModel},
            };
        } else if (propBatch == 4) {
            outStatus = "DRESSING VEHICLES & INDUSTRIAL UNITS...";
            items = {
                {"models/props/cop_car.glb", nullptr, &copCarModel},
                {"models/props/power_box.glb", nullptr, &powerBoxModel},
                {"models/props/steel_shelves.glb", nullptr, &steelShelvesModel},
                {"models/props/boulder_desert.glb", nullptr, &desertBoulderModel},
                {"models/props/barrel_ph.glb", nullptr, &barrelPhModel},
                {"models/props/industrial/propane_tank.glb", nullptr, &propaneTankModel},
                {"models/props/industrial/generator.glb", nullptr, &generatorModel},
                {"models/props/tactical/field_radio.glb", nullptr, &fieldRadioModel},
                {"models/props/industrial/fire_extinguisher.glb", nullptr, &fireExtinguisherModel},
                {"models/props/industrial/security_camera.glb", nullptr, &securityCameraModel},
            };
        } else if (propBatch == 5) {
            outStatus = "DRESSING ARENA STRUCTURES & FOLIAGE...";
            items = {
                {"models/props/industrial/flood_lights.glb", nullptr, &floodLightsModel},
                {"models/props/industrial/aircon_unit.glb", nullptr, &airconUnitModel},
                {"models/props/environment/fir_tree.glb", nullptr, &firTreeModel},
                {"models/props/tactical/military_crate_wood.glb", nullptr, &militaryCrateWoodModel},
                {"models/props/pallet.glb", nullptr, &palletModel},
                {"models/props/fence_fortified.glb", nullptr, &fortifiedFenceModel},
                {"models/props/barrel_tactical.glb", nullptr, &tacticalBarrelModel},
                {"models/props/cargo_blue.glb", nullptr, &cargoBlueModel},
                {"models/props/cargo_red.glb", nullptr, &cargoRedModel},
                {"models/props/streetlight_single.glb", nullptr, &singleStreetlightModel},
                {"models/characters/target_dummy.glb", nullptr, &targetDummyModel},
            };
        } else if (propBatch == 6) {
            outStatus = "DRESSING TRANSIT & BIOME PROPS...";
            items = {
                {"models/props/subway_car.glb", nullptr, &subwayCarModel},
                {"models/props/environment/fern.glb", nullptr, &fernModel},
                {"models/props/environment/rock_moss.glb", nullptr, &rockMossModel},
                {"models/props/environment/shrub_hedge.glb", nullptr, &shrubHedgeModel},
                {"models/props/environment/planter_box.glb", nullptr, &planterBoxModel},
                {"models/props/environment/potted_plant.glb", nullptr, &pottedPlantModel},
                {"models/props/industrial/chainlink_fence.glb", nullptr, &chainlinkFenceModel},
                {"models/props/industrial/fluorescent_light.glb", nullptr, &fluorescentLightModel},
                {"models/props/industrial/airduct_rect.glb", nullptr, &airductRectModel},
                {"models/props/industrial/metal_rack.glb", nullptr, &metalRackModel},
                {"models/props/industrial/hand_truck.glb", nullptr, &handTruckModel},
            };
        } else {
            outStatus = "STAGING ENEMY THREAT RIGS...";
            CpuLoadReq infReq{"models/characters/Infected.glb", "models/characters/Trooper.glb", std::nullopt};
            CpuLoadReq jugReq{"models/characters/Juggernaut.glb", "models/characters/Enforcer.glb", std::nullopt};
            std::vector<CpuLoadReq*> eReqs{&infReq, &jugReq};
            ParallelDecodeBatch(eReqs);

            gameplay::player::OperatorDefinition infDef;
            infDef.id = "infected";
            infDef.modelPath = "models/characters/Infected.glb";
            infDef.facesPositiveZ = true;
            infDef.tintColor = glm::vec4(0.86f, 1.0f, 0.84f, 1.0f);
            FinishCharacterRig(infectedRig, infDef, std::move(infReq.result));

            gameplay::player::OperatorDefinition jugDef;
            jugDef.id = "juggernaut";
            jugDef.modelPath = "models/characters/Juggernaut.glb";
            jugDef.facesPositiveZ = true;
            jugDef.tintColor = glm::vec4(1.0f, 0.94f, 0.92f, 1.0f);
            FinishCharacterRig(juggernautRig, jugDef, std::move(jugReq.result));

            ++m_stageIndex;
            outProgress = static_cast<float>(m_stageIndex) / static_cast<float>(m_totalStages);
            return m_stageIndex < m_totalStages;
        }
        std::vector<CpuLoadReq> reqs(items.size());
        std::vector<CpuLoadReq*> ptrs(items.size());
        for (size_t i = 0; i < items.size(); ++i) {
            reqs[i].primary = items[i].p;
            reqs[i].fallback = items[i].f;
            ptrs[i] = &reqs[i];
        }
        ParallelDecodeBatch(ptrs);
        for (size_t i = 0; i < items.size(); ++i) {
            if (reqs[i].result.has_value()) {
                items[i].dst->Upload(*reqs[i].result);
            }
        }
    }

    ++m_stageIndex;
    outProgress = static_cast<float>(m_stageIndex) / static_cast<float>(m_totalStages);
    return m_stageIndex < m_totalStages;
}

void AssetLibrary::LoadAll(const gameplay::player::OperatorDatabase& operatorDb) {
    BeginStagedLoad(operatorDb);
    std::string status;
    float progress = 0.0f;
    while (LoadNextStage(status, progress)) {
    }
}

void AssetLibrary::DestroyAll() {
    infectedRig.gpu.Destroy();
    juggernautRig.gpu.Destroy();
    for (auto& rig : characterRigs) {
        rig.gpu.Destroy();
    }
    characterRigs.clear();
    operatorRigLookup.clear();

    engine::renderer::GpuModel* props[] = {
        &ammoBoxModel, &medBoxModel, &helmetModel, &toolboxModel, &jerrycanModel,
        &grenadeFragModel, &grenadeSmokeModel, &grenadeFlashModel, &grenadeThermiteModel,
        &barrierA, &barrierB, &barrelModel, &closedCrateModel, &tarpCrateModel,
        &palletModel, &healthPackModel, &ammoClosedModel, &streetlightModel,
        &barrierStrongModel, &coveredCarModel, &storageCartModel, &suvModel,
        &copCarModel, &powerBoxModel, &steelShelvesModel, &desertBoulderModel,
        &barrelPhModel, &propaneTankModel, &generatorModel, &fieldRadioModel,
        &fireExtinguisherModel, &securityCameraModel, &floodLightsModel, &airconUnitModel,
        &firTreeModel, &militaryCrateWoodModel,
        &c4Model, &riotShieldModel, &flagModel, &bombCaseModel, &dropshipLanderModel,
        &supplyDropModel, &droneModel,
        &autoTurretModel, &constructionBarrierModel, &trophyPodModel,
        &fortifiedFenceModel, &tacticalBarrelModel, &cargoBlueModel,
        &cargoRedModel, &singleStreetlightModel, &targetDummyModel,
        &crossbowBoltModel, &empCanisterModel,
        &jammerPodModel, &traumaStationModel, &reconDroneModel,
        &subwayCarModel, &fernModel, &rockMossModel, &shrubHedgeModel,
        &planterBoxModel, &pottedPlantModel, &chainlinkFenceModel,
        &fluorescentLightModel, &airductRectModel, &metalRackModel, &handTruckModel,
    };
    for (engine::renderer::GpuModel* model : props) {
        model->Destroy();
    }
}

const CharacterRigAsset* AssetLibrary::RigForOperator(const std::string& operatorId) const {
    if (const auto it = operatorRigLookup.find(operatorId); it != operatorRigLookup.end()) {
        if (it->second < characterRigs.size() && characterRigs[it->second].gpu.IsValid()) {
            return &characterRigs[it->second];
        }
    }
    return characterRigs.empty() ? nullptr : &characterRigs.front();
}

const CharacterRigAsset* AssetLibrary::RigForSkinIndex(uint32_t skinIndex) const {
    if (characterRigs.empty()) return nullptr;
    size_t idx = static_cast<size_t>(skinIndex) % characterRigs.size();
    if (!characterRigs[idx].gpu.IsValid()) idx = 0;
    return characterRigs[idx].gpu.IsValid() ? &characterRigs[idx] : nullptr;
}

} // namespace game::assets
