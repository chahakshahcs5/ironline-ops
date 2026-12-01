#pragma once

#include "engine/assets/ModelData.hpp"
#include "engine/renderer/Mesh.hpp"
#include "gameplay/player/OperatorCatalog.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace game::assets {

struct CharacterRigAsset {
    std::string operatorId;
    engine::renderer::GpuModel gpu;
    std::optional<engine::assets::ModelData> cpu;
    int32_t idleClip = -1;
    int32_t walkClip = -1;
    int32_t runClip = -1;
    int32_t duckClip = -1;
    int32_t jumpClip = -1;
    int32_t meleeClip = -1;
    int32_t hitClip = -1;
    int32_t deathClip = -1;
    int32_t rightHandNode = -1;
    int32_t leftHandNode = -1;
    bool facesPositiveZ = false;
    glm::vec4 tintColor{1.0f};
};

/// Owns and manages loaded 3D character rigs and world prop GPU models.
struct AssetLibrary {
    CharacterRigAsset infectedRig;
    CharacterRigAsset juggernautRig;
    std::vector<CharacterRigAsset> characterRigs;
    std::unordered_map<std::string, size_t> operatorRigLookup;

    engine::renderer::GpuModel ammoBoxModel;
    engine::renderer::GpuModel medBoxModel;
    engine::renderer::GpuModel helmetModel;
    engine::renderer::GpuModel toolboxModel;
    engine::renderer::GpuModel jerrycanModel;
    engine::renderer::GpuModel grenadeFragModel;
    engine::renderer::GpuModel grenadeSmokeModel;
    engine::renderer::GpuModel grenadeFlashModel;
    engine::renderer::GpuModel grenadeThermiteModel;
    engine::renderer::GpuModel barrierA;
    engine::renderer::GpuModel barrierB;
    engine::renderer::GpuModel barrelModel;
    engine::renderer::GpuModel closedCrateModel;
    engine::renderer::GpuModel tarpCrateModel;
    engine::renderer::GpuModel palletModel;
    engine::renderer::GpuModel healthPackModel;
    engine::renderer::GpuModel ammoClosedModel;
    engine::renderer::GpuModel streetlightModel;
    engine::renderer::GpuModel barrierStrongModel;
    engine::renderer::GpuModel coveredCarModel;
    engine::renderer::GpuModel storageCartModel;
    engine::renderer::GpuModel suvModel;
    engine::renderer::GpuModel copCarModel;
    engine::renderer::GpuModel powerBoxModel;
    engine::renderer::GpuModel steelShelvesModel;
    engine::renderer::GpuModel desertBoulderModel;
    engine::renderer::GpuModel barrelPhModel;
    engine::renderer::GpuModel propaneTankModel;
    engine::renderer::GpuModel generatorModel;
    engine::renderer::GpuModel fieldRadioModel;
    engine::renderer::GpuModel fireExtinguisherModel;
    engine::renderer::GpuModel securityCameraModel;
    engine::renderer::GpuModel floodLightsModel;
    engine::renderer::GpuModel airconUnitModel;
    engine::renderer::GpuModel firTreeModel;
    engine::renderer::GpuModel militaryCrateWoodModel;
    engine::renderer::GpuModel c4Model;
    engine::renderer::GpuModel riotShieldModel;
    engine::renderer::GpuModel flagModel;
    engine::renderer::GpuModel bombCaseModel;
    engine::renderer::GpuModel dropshipLanderModel;
    engine::renderer::GpuModel supplyDropModel;
    engine::renderer::GpuModel droneModel;
    engine::renderer::GpuModel autoTurretModel;
    engine::renderer::GpuModel constructionBarrierModel;
    engine::renderer::GpuModel trophyPodModel;
    engine::renderer::GpuModel fortifiedFenceModel;
    engine::renderer::GpuModel tacticalBarrelModel;
    engine::renderer::GpuModel cargoBlueModel;
    engine::renderer::GpuModel cargoRedModel;
    engine::renderer::GpuModel singleStreetlightModel;
    engine::renderer::GpuModel targetDummyModel;
    engine::renderer::GpuModel crossbowBoltModel;
    engine::renderer::GpuModel empCanisterModel;
    engine::renderer::GpuModel jammerPodModel;
    engine::renderer::GpuModel traumaStationModel;
    engine::renderer::GpuModel reconDroneModel;
    engine::renderer::GpuModel subwayCarModel;
    engine::renderer::GpuModel fernModel;
    engine::renderer::GpuModel rockMossModel;
    engine::renderer::GpuModel shrubHedgeModel;
    engine::renderer::GpuModel planterBoxModel;
    engine::renderer::GpuModel pottedPlantModel;
    engine::renderer::GpuModel chainlinkFenceModel;
    engine::renderer::GpuModel fluorescentLightModel;
    engine::renderer::GpuModel airductRectModel;
    engine::renderer::GpuModel metalRackModel;
    engine::renderer::GpuModel handTruckModel;

    void LoadAll(const gameplay::player::OperatorDatabase& operatorDb);
    void BeginStagedLoad(const gameplay::player::OperatorDatabase& operatorDb);
    /// Advances one boot asset stage; returns true if more stages remain.
    bool LoadNextStage(std::string& outStatus, float& outProgress);
    void DestroyAll();

    [[nodiscard]] const CharacterRigAsset* RigForOperator(const std::string& operatorId) const;
    [[nodiscard]] const CharacterRigAsset* RigForSkinIndex(uint32_t skinIndex) const;

private:
    std::vector<gameplay::player::OperatorDefinition> m_pendingOperators;
    size_t m_stageIndex = 0;
    size_t m_totalStages = 0;
};

} // namespace game::assets
