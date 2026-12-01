#include "scene/WorldPropRenderer.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>

namespace game::scene {

void WorldPropRenderer::RenderCustomProp(
    engine::renderer::Renderer& renderer,
    const game::assets::AssetLibrary& assets,
    const engine::scene::CustomPropPlacement& cp,
    const glm::vec4& tint,
    float emissive,
    bool previewPass) {
    const engine::renderer::GpuModel* model = &assets.barrierA;
    float baseHeight = 1.18f;
    if (cp.propType == "crate") {
        model = &assets.closedCrateModel;
        baseHeight = 0.84f;
    } else if (cp.propType == "cargo_blue") {
        model = assets.cargoBlueModel.IsValid() ? &assets.cargoBlueModel : &assets.closedCrateModel;
        baseHeight = 2.35f;
    } else if (cp.propType == "cargo_red") {
        model = assets.cargoRedModel.IsValid() ? &assets.cargoRedModel : &assets.closedCrateModel;
        baseHeight = 2.35f;
    } else if (cp.propType == "fence") {
        model = &assets.fortifiedFenceModel;
        baseHeight = 1.65f;
    } else if (cp.propType == "barrel_explosive") {
        model = &assets.barrelModel;
        baseHeight = 1.12f;
    } else if (cp.propType == "streetlight") {
        model = &assets.singleStreetlightModel;
        baseHeight = 4.80f;
    } else if (cp.propType == "chainlink_fence") {
        model = assets.chainlinkFenceModel.IsValid() ? &assets.chainlinkFenceModel : &assets.fortifiedFenceModel;
        baseHeight = 2.05f;
    } else if (cp.propType == "metal_rack") {
        model = assets.metalRackModel.IsValid() ? &assets.metalRackModel : &assets.steelShelvesModel;
        baseHeight = 1.95f;
    } else if (cp.propType == "hand_truck") {
        model = assets.handTruckModel.IsValid() ? &assets.handTruckModel : &assets.storageCartModel;
        baseHeight = 1.25f;
    } else if (cp.propType == "planter_box") {
        model = assets.planterBoxModel.IsValid() ? &assets.planterBoxModel : &assets.barrierA;
        baseHeight = 0.85f;
    } else if (cp.propType == "potted_plant") {
        model = assets.pottedPlantModel.IsValid() ? &assets.pottedPlantModel : &assets.fernModel;
        baseHeight = 1.05f;
    } else if (cp.propType == "shrub_hedge") {
        model = assets.shrubHedgeModel.IsValid() ? &assets.shrubHedgeModel : &assets.planterBoxModel;
        baseHeight = 1.35f;
    } else if (cp.propType == "fern") {
        model = assets.fernModel.IsValid() ? &assets.fernModel : &assets.pottedPlantModel;
        baseHeight = 0.90f;
    } else if (cp.propType == "rock_moss") {
        model = assets.rockMossModel.IsValid() ? &assets.rockMossModel : &assets.desertBoulderModel;
        baseHeight = 1.30f;
    } else if (cp.propType == "subway_car") {
        model = assets.subwayCarModel.IsValid() ? &assets.subwayCarModel : &assets.cargoBlueModel;
        baseHeight = 2.75f;
    } else if (cp.propType == "fluorescent_light") {
        model = assets.fluorescentLightModel.IsValid() ? &assets.fluorescentLightModel : &assets.floodLightsModel;
        baseHeight = 0.35f;
    } else if (cp.propType == "airduct_rect") {
        model = assets.airductRectModel.IsValid() ? &assets.airductRectModel : &assets.airconUnitModel;
        baseHeight = 0.75f;
    } else if (cp.propType == "propane_tank") {
        model = assets.propaneTankModel.IsValid() ? &assets.propaneTankModel : &assets.barrelModel;
        baseHeight = 1.10f;
    } else if (cp.propType == "fire_extinguisher") {
        model = assets.fireExtinguisherModel.IsValid() ? &assets.fireExtinguisherModel : &assets.barrelModel;
        baseHeight = 0.82f;
    } else if (cp.propType == "generator") {
        model = assets.generatorModel.IsValid() ? &assets.generatorModel : &assets.powerBoxModel;
        baseHeight = 1.30f;
    } else if (cp.propType == "security_camera") {
        model = assets.securityCameraModel.IsValid() ? &assets.securityCameraModel : &assets.droneModel;
        baseHeight = 0.45f;
    }
    if (!model || !model->IsValid()) return;
    const glm::vec3 sz = model->AabbMax() - model->AabbMin();
    const float sc = (baseHeight * std::clamp(cp.scale, 0.25f, 4.0f)) / std::max(0.08f, sz.y);
    glm::mat4 m = glm::translate(glm::mat4(1.0f), cp.position);
    m = glm::rotate(m, glm::radians(cp.yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
    m = glm::scale(m, glm::vec3(sc));
    m = glm::translate(m, glm::vec3(
        -(model->AabbMin().x + model->AabbMax().x) * 0.5f,
        -model->AabbMin().y,
        -(model->AabbMin().z + model->AabbMax().z) * 0.5f));
    if (previewPass) {
        renderer.DrawPreviewModel(*model, m, tint);
    } else if (emissive > 0.01f || tint != glm::vec4(1.0f)) {
        renderer.DrawTintedModel(*model, m, tint, emissive);
    } else {
        renderer.DrawModel(*model, m);
    }
}

void WorldPropRenderer::RenderMapProps(
    engine::renderer::Renderer& renderer,
    const game::assets::AssetLibrary& assets,
    const engine::scene::MapConfig& mapConfig,
    bool includeDynamicBarrels,
    bool previewPass) {
    const float hx = std::max(20.0f, (mapConfig.boundsMax.x - mapConfig.boundsMin.x) * 0.5f);
    const float hz = std::max(20.0f, (mapConfig.boundsMax.z - mapConfig.boundsMin.z) * 0.5f);

    auto drawGrounded = [&](const engine::renderer::GpuModel& model, const glm::vec3& pos, float targetHeight, float yawDeg) {
        if (!model.IsValid()) return;
        const glm::vec3 sz = model.AabbMax() - model.AabbMin();
        const float sc = targetHeight / std::max(0.08f, sz.y);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), pos);
        m = glm::rotate(m, glm::radians(yawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
        m = glm::scale(m, glm::vec3(sc));
        m = glm::translate(m, glm::vec3(
            -(model.AabbMin().x + model.AabbMax().x) * 0.5f,
            -model.AabbMin().y,
            -(model.AabbMin().z + model.AabbMax().z) * 0.5f));
        if (previewPass) {
            renderer.DrawPreviewModel(model, m);
        } else {
            renderer.DrawModel(model, m);
        }
    };

    const float bx = hx - 4.8f;
    const float bz = hz - 6.2f;
    if (mapConfig.id == "desert_outpost") {
        drawGrounded(assets.desertBoulderModel.IsValid() ? assets.desertBoulderModel : assets.tarpCrateModel,
            glm::vec3(-hx + 3.2f, 0.0f, 12.0f), 2.1f, 24.0f);
        drawGrounded(assets.desertBoulderModel.IsValid() ? assets.desertBoulderModel : assets.tarpCrateModel,
            glm::vec3(hx - 3.2f, 0.0f, -12.0f), 2.3f, 148.0f);
        drawGrounded(assets.tarpCrateModel.IsValid() ? assets.tarpCrateModel : assets.closedCrateModel,
            glm::vec3(-bx + 1.0f, 0.0f, 10.5f), 0.78f, 15.0f);
        drawGrounded(assets.closedCrateModel, glm::vec3(bx - 1.0f, 0.0f, -10.5f), 0.74f, -35.0f);
        drawGrounded(assets.barrelModel, glm::vec3(-bx + 2.4f, 0.0f, -9.2f), 1.24f, 32.0f);
        drawGrounded(assets.barrelModel, glm::vec3(bx - 2.4f, 0.0f, 9.2f), 1.24f, 120.0f);
        drawGrounded(assets.barrierA, glm::vec3(-bx + 4.5f, 0.0f, -bz), 1.18f, 0.0f);
        drawGrounded(assets.barrierA, glm::vec3(bx - 4.5f, 0.0f, bz), 1.18f, 180.0f);
    } else if (mapConfig.id == "industrial_foundry") {
        drawGrounded(assets.powerBoxModel.IsValid() ? assets.powerBoxModel : assets.storageCartModel,
            glm::vec3(-hx + 1.8f, 0.0f, -9.5f), 1.75f, 90.0f);
        drawGrounded(assets.powerBoxModel.IsValid() ? assets.powerBoxModel : assets.storageCartModel,
            glm::vec3(hx - 1.8f, 0.0f, 9.5f), 1.75f, -90.0f);
        drawGrounded(assets.steelShelvesModel.IsValid() ? assets.steelShelvesModel : assets.storageCartModel,
            glm::vec3(-hx + 2.2f, 0.0f, 9.8f), 1.95f, 90.0f);
        drawGrounded(assets.steelShelvesModel.IsValid() ? assets.steelShelvesModel : assets.storageCartModel,
            glm::vec3(hx - 2.2f, 0.0f, -9.8f), 1.95f, -90.0f);
        drawGrounded(assets.storageCartModel, glm::vec3(-bx + 2.0f, 0.0f, -bz), 1.45f, 12.0f);
        drawGrounded(assets.barrelModel, glm::vec3(-bx, 0.0f, bz + 0.8f), 1.26f, 20.0f);
        drawGrounded(assets.tacticalBarrelModel.IsValid() ? assets.tacticalBarrelModel : assets.barrelModel,
            glm::vec3(bx, 0.0f, -bz - 0.8f), 1.26f, 110.0f);
        drawGrounded(assets.palletModel, glm::vec3(-hx + 2.2f, 0.0f, 0.0f), 0.34f, 14.0f);
        drawGrounded(assets.singleStreetlightModel, glm::vec3(hx - 1.4f, 0.0f, -12.0f), 5.2f, -90.0f);
        drawGrounded(assets.barrierB.IsValid() ? assets.barrierB : assets.barrierA,
            glm::vec3(bx - 4.0f, 0.0f, bz), 1.24f, 180.0f);
    } else if (mapConfig.id == "cargo_depot") {
        drawGrounded(assets.storageCartModel, glm::vec3(-hx + 2.4f, 0.0f, -12.0f), 1.58f, 90.0f);
        drawGrounded(assets.powerBoxModel.IsValid() ? assets.powerBoxModel : assets.closedCrateModel,
            glm::vec3(hx - 2.2f, 0.0f, 12.0f), 1.70f, -90.0f);
        drawGrounded(assets.steelShelvesModel.IsValid() ? assets.steelShelvesModel : assets.closedCrateModel,
            glm::vec3(hx - 2.2f, 0.0f, -12.0f), 1.90f, -90.0f);
        drawGrounded(assets.cargoBlueModel.IsValid() ? assets.cargoBlueModel : assets.closedCrateModel,
            glm::vec3(-hx + 2.6f, 0.0f, 12.0f), 2.35f, 90.0f);
        drawGrounded(assets.cargoRedModel.IsValid() ? assets.cargoRedModel : assets.closedCrateModel,
            glm::vec3(hx - 2.6f, 0.0f, 0.0f), 2.35f, -90.0f);
        drawGrounded(assets.fortifiedFenceModel, glm::vec3(-hx + 1.8f, 0.0f, 0.0f), 1.65f, 90.0f);
        drawGrounded(assets.palletModel, glm::vec3(-bx + 3.8f, 0.0f, bz), 0.36f, 22.0f);
        drawGrounded(assets.closedCrateModel, glm::vec3(-bx + 2.0f, 0.0f, bz), 0.82f, 18.0f);
        drawGrounded(assets.tarpCrateModel.IsValid() ? assets.tarpCrateModel : assets.closedCrateModel,
            glm::vec3(bx - 2.0f, 0.0f, -bz), 0.88f, -24.0f);
        drawGrounded(assets.tacticalBarrelModel.IsValid() ? assets.tacticalBarrelModel : assets.barrelModel,
            glm::vec3(-bx, 0.0f, -bz), 1.28f, 45.0f);
        drawGrounded(assets.barrelModel, glm::vec3(bx, 0.0f, bz), 1.28f, 130.0f);
        drawGrounded(assets.barrierA, glm::vec3(-bx + 4.5f, 0.0f, -bz), 1.24f, 0.0f);
        drawGrounded(assets.barrierA, glm::vec3(bx - 4.5f, 0.0f, bz), 1.24f, 180.0f);
    } else if (mapConfig.id == "training_compound") {
        drawGrounded(assets.steelShelvesModel.IsValid() ? assets.steelShelvesModel : assets.closedCrateModel,
            glm::vec3(-hx + 2.0f, 0.0f, 0.0f), 1.90f, 90.0f);
        drawGrounded(assets.powerBoxModel.IsValid() ? assets.powerBoxModel : assets.closedCrateModel,
            glm::vec3(hx - 2.0f, 0.0f, 0.0f), 1.72f, -90.0f);
        drawGrounded(assets.fortifiedFenceModel, glm::vec3(-hx + 1.6f, 0.0f, -12.5f), 1.60f, 90.0f);
        drawGrounded(assets.fortifiedFenceModel, glm::vec3(hx - 1.6f, 0.0f, 12.5f), 1.60f, -90.0f);
        drawGrounded(assets.palletModel, glm::vec3(-bx + 3.2f, 0.0f, bz), 0.34f, -12.0f);
        drawGrounded(assets.tarpCrateModel.IsValid() ? assets.tarpCrateModel : assets.closedCrateModel,
            glm::vec3(-bx + 1.8f, 0.0f, bz), 0.78f, 14.0f);
        drawGrounded(assets.closedCrateModel, glm::vec3(bx - 1.8f, 0.0f, -bz), 0.72f, -20.0f);
        drawGrounded(assets.barrierA, glm::vec3(-bx + 4.2f, 0.0f, -bz), 1.24f, 0.0f);
        drawGrounded(assets.barrierB.IsValid() ? assets.barrierB : assets.barrierA,
            glm::vec3(bx - 4.2f, 0.0f, bz), 1.24f, 180.0f);
        drawGrounded(assets.tacticalBarrelModel.IsValid() ? assets.tacticalBarrelModel : assets.barrelModel,
            glm::vec3(-bx, 0.0f, -bz), 1.26f, 20.0f);
        drawGrounded(assets.barrelModel, glm::vec3(bx, 0.0f, bz), 1.26f, 115.0f);
    } else if (mapConfig.id == "arctic_outpost") {
        // Arctic Research Station: conifers, generators, flood lights, HVAC, radios, crates & security posts
        drawGrounded(assets.firTreeModel.IsValid() ? assets.firTreeModel : assets.tarpCrateModel,
            glm::vec3(-hx + 2.8f, 0.0f, -15.5f), 4.6f, 18.0f);
        drawGrounded(assets.firTreeModel.IsValid() ? assets.firTreeModel : assets.tarpCrateModel,
            glm::vec3(hx - 2.8f, 0.0f, 15.5f), 4.9f, -42.0f);
        drawGrounded(assets.firTreeModel, glm::vec3(-hx + 3.2f, 0.0f, 14.2f), 4.2f, 84.0f);
        drawGrounded(assets.firTreeModel, glm::vec3(hx - 3.2f, 0.0f, -14.2f), 4.4f, 152.0f);
        drawGrounded(assets.generatorModel.IsValid() ? assets.generatorModel : assets.powerBoxModel,
            glm::vec3(-bx + 2.4f, 0.0f, -bz), 1.32f, 22.0f);
        drawGrounded(assets.generatorModel.IsValid() ? assets.generatorModel : assets.powerBoxModel,
            glm::vec3(bx - 2.4f, 0.0f, bz), 1.32f, 202.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(-bx + 4.8f, 0.0f, bz + 2.0f), 2.15f, -35.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(bx - 4.8f, 0.0f, -bz - 2.0f), 2.15f, 145.0f);
        drawGrounded(assets.airconUnitModel, glm::vec3(-12.2f, 0.0f, 3.6f), 1.15f, 90.0f);
        drawGrounded(assets.airconUnitModel, glm::vec3(12.2f, 0.0f, -3.6f), 1.15f, -90.0f);
        drawGrounded(assets.fieldRadioModel, glm::vec3(0.8f, 2.22f, -0.8f), 0.55f, -25.0f);
        drawGrounded(assets.militaryCrateWoodModel.IsValid() ? assets.militaryCrateWoodModel : assets.closedCrateModel,
            glm::vec3(-bx + 1.2f, 0.0f, bz), 0.85f, 15.0f);
        drawGrounded(assets.militaryCrateWoodModel.IsValid() ? assets.militaryCrateWoodModel : assets.closedCrateModel,
            glm::vec3(bx - 1.2f, 0.0f, -bz), 0.85f, -15.0f);
        drawGrounded(assets.fireExtinguisherModel, glm::vec3(-12.0f, 0.0f, -4.4f), 0.82f, 45.0f);
        drawGrounded(assets.securityCameraModel, glm::vec3(-3.82f, 3.12f, 2.95f), 0.42f, -135.0f);
    } else if (mapConfig.id == "metro_bunker") {
        // Subterranean Transit Station: stationary trackbed railcars, racks, hand trucks, ceiling ducts & lights
        drawGrounded(assets.subwayCarModel.IsValid() ? assets.subwayCarModel : assets.cargoBlueModel,
            glm::vec3(-1.55f, -0.35f, -7.8f), 4.4f, 0.0f);
        drawGrounded(assets.subwayCarModel.IsValid() ? assets.subwayCarModel : assets.cargoRedModel,
            glm::vec3(1.55f, -0.35f, 7.8f), 4.4f, 180.0f);
        drawGrounded(assets.metalRackModel.IsValid() ? assets.metalRackModel : assets.steelShelvesModel,
            glm::vec3(-18.8f, 0.26f, -9.5f), 2.10f, 90.0f);
        drawGrounded(assets.metalRackModel.IsValid() ? assets.metalRackModel : assets.steelShelvesModel,
            glm::vec3(18.8f, 0.26f, 9.5f), 2.10f, -90.0f);
        drawGrounded(assets.handTruckModel.IsValid() ? assets.handTruckModel : assets.storageCartModel,
            glm::vec3(-14.6f, 0.26f, 7.2f), 1.35f, 35.0f);
        drawGrounded(assets.handTruckModel.IsValid() ? assets.handTruckModel : assets.storageCartModel,
            glm::vec3(14.6f, 0.26f, -7.2f), 1.35f, -145.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(-9.5f, 4.95f, -10.0f), 2.20f, 90.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(9.5f, 4.95f, -10.0f), 2.20f, 90.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(-9.5f, 4.95f, 10.0f), 2.20f, 90.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(9.5f, 4.95f, 10.0f), 2.20f, 90.0f);
        drawGrounded(assets.airductRectModel, glm::vec3(-15.5f, 4.80f, 0.0f), 3.10f, 90.0f);
        drawGrounded(assets.airductRectModel, glm::vec3(15.5f, 4.80f, 0.0f), 3.10f, 90.0f);
    } else if (mapConfig.id == "skyline_helipad") {
        // High-Altitude Corporate Rooftop: HVAC ducting, penthouses units, helipad perimeter floodlights & fencing
        drawGrounded(assets.airconUnitModel, glm::vec3(-14.5f, 2.84f, -4.4f), 1.35f, 90.0f);
        drawGrounded(assets.airconUnitModel, glm::vec3(14.5f, 2.84f, 4.4f), 1.35f, -90.0f);
        drawGrounded(assets.airductRectModel, glm::vec3(-14.5f, 2.84f, 4.4f), 2.40f, 0.0f);
        drawGrounded(assets.airductRectModel, glm::vec3(14.5f, 2.84f, -4.4f), 2.40f, 180.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(-6.4f, 0.0f, -6.4f), 2.25f, 45.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(6.4f, 0.0f, -6.4f), 2.25f, -45.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(-6.4f, 0.0f, 6.4f), 2.25f, 135.0f);
        drawGrounded(assets.floodLightsModel, glm::vec3(6.4f, 0.0f, 6.4f), 2.25f, -135.0f);
        drawGrounded(assets.chainlinkFenceModel.IsValid() ? assets.chainlinkFenceModel : assets.fortifiedFenceModel,
            glm::vec3(-19.5f, 0.0f, -14.0f), 2.40f, 0.0f);
        drawGrounded(assets.chainlinkFenceModel.IsValid() ? assets.chainlinkFenceModel : assets.fortifiedFenceModel,
            glm::vec3(19.5f, 0.0f, 14.0f), 2.40f, 180.0f);
        drawGrounded(assets.chainlinkFenceModel.IsValid() ? assets.chainlinkFenceModel : assets.fortifiedFenceModel,
            glm::vec3(-19.5f, 0.0f, 14.0f), 2.40f, 0.0f);
        drawGrounded(assets.chainlinkFenceModel.IsValid() ? assets.chainlinkFenceModel : assets.fortifiedFenceModel,
            glm::vec3(19.5f, 0.0f, -14.0f), 2.40f, 180.0f);
        drawGrounded(assets.handTruckModel, glm::vec3(-10.8f, 0.0f, 10.6f), 1.30f, -20.0f);
        drawGrounded(assets.handTruckModel, glm::vec3(10.8f, 0.0f, -10.6f), 1.30f, 160.0f);
    } else if (mapConfig.id == "bio_greenhouse") {
        // Botanical Conservatory: real CC0 ferns, hedges, planters, potted plants & moss boulders
        drawGrounded(assets.fernModel, glm::vec3(-1.5f, 0.98f, -1.5f), 1.35f, 20.0f);
        drawGrounded(assets.fernModel, glm::vec3(1.5f, 0.98f, 1.5f), 1.35f, 145.0f);
        drawGrounded(assets.fernModel, glm::vec3(-6.8f, 1.11f, -8.5f), 1.45f, -35.0f);
        drawGrounded(assets.fernModel, glm::vec3(6.8f, 1.11f, 8.5f), 1.45f, 110.0f);
        drawGrounded(assets.shrubHedgeModel, glm::vec3(-9.5f, 1.11f, 6.2f), 1.55f, 0.0f);
        drawGrounded(assets.shrubHedgeModel, glm::vec3(9.5f, 1.11f, -6.2f), 1.55f, 180.0f);
        drawGrounded(assets.shrubHedgeModel, glm::vec3(-18.8f, 0.0f, -12.0f), 1.75f, 90.0f);
        drawGrounded(assets.shrubHedgeModel, glm::vec3(18.8f, 0.0f, 12.0f), 1.75f, -90.0f);
        drawGrounded(assets.planterBoxModel, glm::vec3(-11.0f, 0.0f, -13.5f), 1.85f, 14.0f);
        drawGrounded(assets.planterBoxModel, glm::vec3(11.0f, 0.0f, 13.5f), 1.85f, -166.0f);
        drawGrounded(assets.planterBoxModel, glm::vec3(-18.2f, 0.0f, 8.5f), 1.80f, 90.0f);
        drawGrounded(assets.planterBoxModel, glm::vec3(18.2f, 0.0f, -8.5f), 1.80f, -90.0f);
        drawGrounded(assets.pottedPlantModel, glm::vec3(-2.4f, 0.0f, -5.6f), 1.10f, 15.0f);
        drawGrounded(assets.pottedPlantModel, glm::vec3(2.4f, 0.0f, 5.6f), 1.10f, 195.0f);
        drawGrounded(assets.pottedPlantModel, glm::vec3(-11.2f, 0.0f, 0.0f), 1.15f, 45.0f);
        drawGrounded(assets.pottedPlantModel, glm::vec3(11.2f, 0.0f, 0.0f), 1.15f, -135.0f);
        drawGrounded(assets.rockMossModel, glm::vec3(-1.8f, 0.98f, 1.7f), 1.55f, 30.0f);
        drawGrounded(assets.rockMossModel, glm::vec3(1.8f, 0.98f, -1.7f), 1.55f, -110.0f);
        drawGrounded(assets.rockMossModel, glm::vec3(-20.2f, 0.0f, -16.5f), 1.85f, 70.0f);
        drawGrounded(assets.rockMossModel, glm::vec3(20.2f, 0.0f, 16.5f), 1.85f, -70.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(-13.8f, 5.85f, 0.0f), 2.40f, 0.0f);
        drawGrounded(assets.fluorescentLightModel, glm::vec3(13.8f, 5.85f, 0.0f), 2.40f, 0.0f);
    } else {
        // Urban Courtyard: civic perimeter vehicles, streetlamps, and Jersey roadblocks
        drawGrounded(assets.coveredCarModel, glm::vec3(-hx + 2.4f, 0.0f, 9.2f), 1.84f, 4.0f);
        drawGrounded(assets.suvModel, glm::vec3(hx - 2.4f, 0.0f, -9.2f), 1.92f, 184.0f);
        drawGrounded(assets.copCarModel, glm::vec3(hx - 2.6f, 0.0f, 10.8f), 1.76f, 176.0f);
        drawGrounded(assets.storageCartModel, glm::vec3(-hx + 2.6f, 0.0f, -12.5f), 1.60f, 90.0f);

        drawGrounded(assets.streetlightModel, glm::vec3(-hx + 1.4f, 0.0f, -11.5f), 5.6f, 90.0f);
        drawGrounded(assets.streetlightModel, glm::vec3(-hx + 1.4f, 0.0f, 11.5f), 5.6f, 90.0f);
        drawGrounded(assets.streetlightModel, glm::vec3(hx - 1.4f, 0.0f, -11.5f), 5.6f, -90.0f);
        drawGrounded(assets.streetlightModel, glm::vec3(hx - 1.4f, 0.0f, 11.5f), 5.6f, -90.0f);

        drawGrounded(assets.barrierA, glm::vec3(-bx + 4.5f, 0.0f, -bz), 1.32f, 0.0f);
        drawGrounded(assets.barrierB.IsValid() ? assets.barrierB : assets.barrierA,
            glm::vec3(bx - 4.5f, 0.0f, -bz), 1.32f, 180.0f);
        drawGrounded(assets.barrierA, glm::vec3(-bx + 4.5f, 0.0f, bz), 1.32f, 0.0f);
        drawGrounded(assets.barrierB.IsValid() ? assets.barrierB : assets.barrierA,
            glm::vec3(bx - 4.5f, 0.0f, bz), 1.32f, 180.0f);

        drawGrounded(assets.barrelModel, glm::vec3(-bx, 0.0f, -bz - 1.2f), 1.28f, 20.0f);
        drawGrounded(assets.barrelModel, glm::vec3(bx, 0.0f, -bz - 1.2f), 1.28f, 115.0f);
        drawGrounded(assets.tarpCrateModel.IsValid() ? assets.tarpCrateModel : assets.closedCrateModel,
            glm::vec3(-bx - 0.6f, 0.0f, bz + 2.2f), 0.58f, 18.0f);
        drawGrounded(assets.tarpCrateModel.IsValid() ? assets.tarpCrateModel : assets.closedCrateModel,
            glm::vec3(bx + 0.6f, 0.0f, bz + 2.2f), 0.58f, -32.0f);
    }

    for (const auto& cp : mapConfig.customProps) {
        if (!includeDynamicBarrels &&
            (cp.propType == "barrel_explosive" || cp.propType == "propane_tank" ||
             cp.propType == "fire_extinguisher" || cp.propType == "generator" ||
             cp.propType == "security_camera")) {
            continue;
        }
        RenderCustomProp(renderer, assets, cp, glm::vec4(1.0f), 0.0f, previewPass);
    }
}

void WorldPropRenderer::RenderMatchEntities(
    engine::renderer::Renderer& renderer,
    engine::renderer::VfxRenderer& vfx,
    const game::assets::AssetLibrary& assets,
    const gameplay::game_modes::MatchWorldView& worldView,
    const gameplay::game_modes::MatchSnapshot& modeSnap,
    float animTimeSec) {
    auto drawPickupPad = [&](const glm::vec3& basePos, const glm::vec4& padCol) {
        // Subtle grounded low-profile matte pelican pad (removes distracting arcade neon boxes)
        const glm::vec4 darkBase(0.06f, 0.07f, 0.09f, 1.0f);
        const glm::mat4 plate = glm::scale(
            glm::translate(glm::mat4(1.0f), glm::vec3(basePos.x, 0.015f, basePos.z)),
            glm::vec3(0.56f, 0.024f, 0.56f));
        vfx.DrawColoredBox(renderer, plate, darkBase, 0.0f);
        const float pulse = 0.45f + 0.35f * std::sin(animTimeSec * 3.2f + basePos.x + basePos.z);
        const glm::mat4 accent = glm::scale(
            glm::translate(glm::mat4(1.0f), glm::vec3(basePos.x, 0.030f, basePos.z + 0.23f)),
            glm::vec3(0.24f, 0.014f, 0.032f));
        vfx.DrawColoredBox(renderer, accent, padCol, 0.45f * pulse);
    };

    auto drawGroundedPickup = [&](
        const engine::renderer::GpuModel& model,
        const glm::vec3& pos,
        float targetMax,
        float yawRad,
        const glm::vec4& padCol,
        const glm::vec4& tint = glm::vec4(1.0f),
        float emissive = 0.14f) {
        drawPickupPad(pos, padCol);
        const glm::vec3 sz = model.AabbMax() - model.AabbMin();
        const float sc = targetMax / std::max({sz.x, sz.y, sz.z, 0.01f});
        const float bob = 0.16f + 0.045f * std::sin(animTimeSec * 2.6f + pos.x * 0.7f);
        const float spinYaw = yawRad + animTimeSec * 1.15f;
        glm::mat4 mtx = glm::translate(glm::mat4(1.0f), glm::vec3(pos.x, bob, pos.z));
        mtx = glm::rotate(mtx, spinYaw, glm::vec3(0.0f, 1.0f, 0.0f));
        mtx = glm::scale(mtx, glm::vec3(sc));
        mtx = glm::translate(mtx, glm::vec3(
            -(model.AabbMin().x + model.AabbMax().x) * 0.5f,
            -model.AabbMin().y,
            -(model.AabbMin().z + model.AabbMax().z) * 0.5f));
        renderer.DrawTintedModel(model, mtx, tint, emissive);
    };

    for (const auto& p : worldView.worldPickups) {
        if (!p.available) continue;
        const float restingYaw = static_cast<float>(p.id) * 0.65f;

        if (p.kind == gameplay::game_modes::WorldPickupKind::AmmoCrate) {
            const auto& mdl = assets.ammoClosedModel.IsValid() ? assets.ammoClosedModel : assets.ammoBoxModel;
            if (mdl.IsValid()) {
                drawGroundedPickup(mdl, p.position, 0.74f, restingYaw, glm::vec4(0.98f, 0.74f, 0.20f, 1.0f), glm::vec4(1.0f), 0.12f);
                continue;
            }
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::Medkit) {
            const auto& mdl = assets.healthPackModel.IsValid() ? assets.healthPackModel : assets.medBoxModel;
            if (mdl.IsValid()) {
                drawGroundedPickup(mdl, p.position, 0.70f, restingYaw, glm::vec4(0.18f, 0.96f, 0.56f, 1.0f), glm::vec4(1.0f), 0.16f);
                continue;
            }
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::ArmorPlate && assets.helmetModel.IsValid()) {
            drawGroundedPickup(assets.helmetModel, p.position, 0.62f, restingYaw, glm::vec4(0.28f, 0.76f, 1.00f, 1.0f), glm::vec4(0.90f, 0.97f, 1.06f, 1.0f), 0.14f);
            continue;
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::CashBundle && assets.toolboxModel.IsValid()) {
            drawGroundedPickup(assets.toolboxModel, p.position, 0.56f, restingYaw, glm::vec4(0.32f, 0.94f, 0.42f, 1.0f), glm::vec4(1.0f), 0.12f);
            continue;
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::Overdrive) {
            if (p.oneShotDrop && assets.supplyDropModel.IsValid()) {
                drawGroundedPickup(assets.supplyDropModel, p.position, 0.74f, restingYaw, glm::vec4(1.00f, 0.48f, 0.16f, 1.0f), glm::vec4(1.0f), 0.18f);
                continue;
            }
            if (assets.jerrycanModel.IsValid()) {
                drawGroundedPickup(assets.jerrycanModel, p.position, 0.48f, restingYaw, glm::vec4(1.00f, 0.48f, 0.16f, 1.0f), glm::vec4(1.0f), 0.14f);
                continue;
            }
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::FragSatchel && assets.grenadeFragModel.IsValid()) {
            drawGroundedPickup(assets.grenadeFragModel, p.position, 0.36f, restingYaw, glm::vec4(0.92f, 0.62f, 0.24f, 1.0f));
            continue;
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::SmokeCanister && assets.grenadeSmokeModel.IsValid()) {
            drawGroundedPickup(assets.grenadeSmokeModel, p.position, 0.36f, restingYaw, glm::vec4(0.70f, 0.84f, 0.96f, 1.0f));
            continue;
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::FlashCanister && assets.grenadeFlashModel.IsValid()) {
            drawGroundedPickup(assets.grenadeFlashModel, p.position, 0.36f, restingYaw, glm::vec4(0.96f, 0.94f, 0.45f, 1.0f));
            continue;
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::DroppedWeapon) {
            const auto& mdl = assets.bombCaseModel.IsValid() ? assets.bombCaseModel : assets.ammoBoxModel;
            if (mdl.IsValid()) {
                drawGroundedPickup(mdl, p.position, 0.68f, restingYaw, glm::vec4(0.98f, 0.78f, 0.24f, 1.0f),
                    glm::vec4(1.0f, 0.88f, 0.42f, 1.0f), 0.35f);
                continue;
            }
        }
        if (p.kind == gameplay::game_modes::WorldPickupKind::StimShot) {
            const auto& mdl = assets.healthPackModel.IsValid() ? assets.healthPackModel : assets.medBoxModel;
            if (mdl.IsValid()) {
                drawGroundedPickup(mdl, p.position, 0.56f, restingYaw, glm::vec4(0.24f, 0.98f, 0.68f, 1.0f),
                    glm::vec4(0.32f, 1.00f, 0.78f, 1.0f), 0.36f);
                continue;
            }
        }

        drawPickupPad(p.position, glm::vec4(0.35f, 0.85f, 0.55f, 1.0f));
        glm::mat4 mtx = glm::translate(glm::mat4(1.0f), glm::vec3(p.position.x, 0.24f, p.position.z));
        mtx = glm::rotate(mtx, restingYaw + animTimeSec, glm::vec3(0.0f, 1.0f, 0.0f));
        mtx = glm::scale(mtx, glm::vec3(0.36f, 0.28f, 0.36f));
        vfx.DrawColoredBox(renderer, mtx, glm::vec4(0.35f, 0.85f, 0.55f, 1.0f), 0.45f);
    }

    for (const auto& proj : worldView.projectiles) {
        if (proj.isCrossbowBolt) {
            const glm::vec3 dir = (glm::length(proj.forward) > 0.01f) ? glm::normalize(proj.forward) : glm::vec3(0.0f, 0.0f, 1.0f);
            const float yaw = std::atan2(dir.x, dir.z);
            const float pitch = -std::asin(std::clamp(dir.y, -0.999f, 0.999f));
            if (assets.crossbowBoltModel.IsValid()) {
                const glm::vec3 sz = assets.crossbowBoltModel.AabbMax() - assets.crossbowBoltModel.AabbMin();
                const float sc = 0.62f / std::max({sz.x, sz.y, sz.z, 0.01f});
                const glm::vec3 center = (assets.crossbowBoltModel.AabbMin() + assets.crossbowBoltModel.AabbMax()) * 0.5f;
                glm::mat4 mtx = glm::translate(glm::mat4(1.0f), proj.position);
                mtx = glm::rotate(mtx, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                mtx = glm::rotate(mtx, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
                mtx = glm::scale(mtx, glm::vec3(sc));
                mtx = glm::translate(mtx, -center);
                renderer.DrawTintedModel(assets.crossbowBoltModel, mtx, glm::vec4(1.0f), proj.stuck ? 0.35f : 0.15f);
            } else {
                glm::mat4 mtx = glm::translate(glm::mat4(1.0f), proj.position);
                mtx = glm::rotate(mtx, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
                mtx = glm::rotate(mtx, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
                mtx = glm::scale(mtx, glm::vec3(0.04f, 0.04f, 0.55f));
                vfx.DrawColoredBox(renderer, mtx, glm::vec4(0.88f, 0.72f, 0.25f, 1.0f), 0.35f);
            }
        } else if (proj.isStickyC4 && assets.c4Model.IsValid()) {
            const glm::vec3 sz = assets.c4Model.AabbMax() - assets.c4Model.AabbMin();
            const float c4Scale = 0.34f / std::max({sz.x, sz.y, sz.z, 0.01f});
            const glm::vec3 center = (assets.c4Model.AabbMin() + assets.c4Model.AabbMax()) * 0.5f;
            glm::mat4 mtx = glm::translate(glm::mat4(1.0f), proj.position);
            mtx = glm::scale(mtx, glm::vec3(c4Scale));
            mtx = glm::translate(mtx, -center);
            const float blink = 0.5f + 0.5f * std::sin(animTimeSec * 14.0f);
            renderer.DrawTintedModel(assets.c4Model, mtx, glm::vec4(1.0f), 0.25f + 0.65f * blink);
        } else {
            const engine::renderer::GpuModel* gModel = &assets.grenadeFragModel;
            glm::vec4 extraTint(1.0f);
            float extraGlow = proj.isRocket ? 0.95f : 0.22f;
            if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Smoke && assets.grenadeSmokeModel.IsValid()) {
                gModel = &assets.grenadeSmokeModel;
            } else if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Flash && assets.grenadeFlashModel.IsValid()) {
                gModel = &assets.grenadeFlashModel;
            } else if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Molotov && assets.grenadeThermiteModel.IsValid()) {
                gModel = &assets.grenadeThermiteModel;
                extraTint = glm::vec4(1.0f, 0.55f, 0.20f, 1.0f);
                extraGlow = 0.85f;
            } else if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Decoy) {
                if (assets.grenadeFlashModel.IsValid()) gModel = &assets.grenadeFlashModel;
                extraTint = glm::vec4(0.35f, 0.85f, 0.95f, 1.0f);
                extraGlow = 0.55f;
            } else if (proj.throwableKind == gameplay::game_modes::ThrowableKind::Emp) {
                if (assets.empCanisterModel.IsValid()) gModel = &assets.empCanisterModel;
                else if (assets.grenadeSmokeModel.IsValid()) gModel = &assets.grenadeSmokeModel;
                extraTint = glm::vec4(0.28f, 0.78f, 1.0f, 1.0f);
                extraGlow = 0.95f;
            }
            if (gModel->IsValid()) {
                const glm::vec3 sz = gModel->AabbMax() - gModel->AabbMin();
                const float grScale = 0.28f / std::max({sz.x, sz.y, sz.z, 0.01f});
                const glm::vec3 center = (gModel->AabbMin() + gModel->AabbMax()) * 0.5f;
                glm::mat4 mtx = glm::translate(glm::mat4(1.0f), proj.position);
                if (proj.isRocket && glm::length(proj.forward) > 0.01f) {
                    const glm::vec3 d = glm::normalize(proj.forward);
                    mtx = glm::rotate(mtx, std::atan2(d.x, d.z), glm::vec3(0.0f, 1.0f, 0.0f));
                    mtx = glm::rotate(mtx, -std::asin(std::clamp(d.y, -0.999f, 0.999f)), glm::vec3(1.0f, 0.0f, 0.0f));
                } else if (!proj.stuck) {
                    mtx = glm::rotate(mtx, animTimeSec * 9.0f, glm::vec3(1.0f, 0.7f, 0.3f));
                }
                mtx = glm::scale(mtx, glm::vec3(grScale));
                mtx = glm::translate(mtx, -center);
                const glm::vec4 tint = proj.isStickyC4
                    ? glm::vec4(0.95f, 0.25f, 0.22f, 1.0f)
                    : extraTint;
                const float gGlow = proj.isStickyC4
                    ? (0.5f + 0.5f * std::sin(animTimeSec * 14.0f)) * 1.4f
                    : extraGlow;
                renderer.DrawTintedModel(*gModel, mtx, tint, gGlow);
            } else {
                glm::mat4 mtx = glm::translate(glm::mat4(1.0f), proj.position);
                if (!proj.stuck) mtx = glm::rotate(mtx, animTimeSec * 9.0f, glm::vec3(1.0f, 0.7f, 0.3f));
                mtx = glm::scale(mtx, glm::vec3(0.20f, 0.24f, 0.20f));
                vfx.DrawColoredBox(renderer, mtx, glm::vec4(0.28f, 0.38f, 0.24f, 1.0f), 0.25f);
            }
        // Physical projectile body rendered cleanly without blocky colored trail boxes
        }
    }

    for (const auto& b : worldView.activeBullets) {
        if (glm::length(b.velocity) > 0.1f) {
            const glm::vec3 dir = glm::normalize(b.velocity);
            vfx.DrawPhysicalBullet(
                renderer,
                b.position,
                dir,
                static_cast<uint8_t>(b.category),
                b.rollRad);
        }
    }

    auto drawPropGrounded = [&](const engine::renderer::GpuModel& mod, const gameplay::game_modes::PropVisualState& prop, const glm::vec4& tint, float emissive) {
        const glm::vec3 sz = mod.AabbMax() - mod.AabbMin();
        const float sc = (prop.halfExtents.y * 2.0f) / std::max(0.05f, sz.y);
        glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(prop.position.x, prop.position.y - prop.halfExtents.y, prop.position.z));
        m = glm::scale(m, glm::vec3(sc));
        m = glm::translate(m, glm::vec3(
            -(mod.AabbMin().x + mod.AabbMax().x) * 0.5f,
            -mod.AabbMin().y,
            -(mod.AabbMin().z + mod.AabbMax().z) * 0.5f));
        renderer.DrawTintedModel(mod, m, tint, emissive);
    };

    for (const auto& prop : worldView.destructibles) {
        if (prop.destroyed) continue;
        const engine::renderer::GpuModel& barrelAsset =
            ((prop.id % 3u == 0u) && assets.tacticalBarrelModel.IsValid())
                ? assets.tacticalBarrelModel
                : (((prop.id % 3u == 1u) && assets.propaneTankModel.IsValid())
                    ? assets.propaneTankModel
                    : assets.barrelModel);
        if (prop.kind == 0u && barrelAsset.IsValid()) {
            drawPropGrounded(barrelAsset, prop, glm::vec4(1.0f, 0.26f, 0.20f, 1.0f), 0.12f);
        } else if (prop.kind == 1u && assets.closedCrateModel.IsValid()) {
            const glm::vec3 sz = assets.closedCrateModel.AabbMax() - assets.closedCrateModel.AabbMin();
            const glm::vec3 boxSz = prop.halfExtents * 2.0f;
            const float sc = std::min({
                boxSz.x / std::max(0.05f, sz.x),
                boxSz.y / std::max(0.05f, sz.y),
                boxSz.z / std::max(0.05f, sz.z)
            });
            glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(prop.position.x, prop.position.y - prop.halfExtents.y, prop.position.z));
            m = glm::scale(m, glm::vec3(sc));
            m = glm::translate(m, glm::vec3(
                -(assets.closedCrateModel.AabbMin().x + assets.closedCrateModel.AabbMax().x) * 0.5f,
                -assets.closedCrateModel.AabbMin().y,
                -(assets.closedCrateModel.AabbMin().z + assets.closedCrateModel.AabbMax().z) * 0.5f));
            renderer.DrawTintedModel(assets.closedCrateModel, m, glm::vec4(1.0f), 0.0f);
        } else if (prop.kind == 4u && assets.propaneTankModel.IsValid()) {
            drawPropGrounded(assets.propaneTankModel, prop, glm::vec4(1.0f, 0.55f, 0.22f, 1.0f), 0.14f);
        } else if (prop.kind == 5u && assets.fireExtinguisherModel.IsValid()) {
            drawPropGrounded(assets.fireExtinguisherModel, prop, glm::vec4(1.0f, 0.24f, 0.22f, 1.0f), 0.10f);
        } else if (prop.kind == 6u && assets.generatorModel.IsValid()) {
            drawPropGrounded(assets.generatorModel, prop, glm::vec4(0.86f, 0.94f, 1.0f, 1.0f), 0.16f);
        } else if (prop.kind == 7u && assets.securityCameraModel.IsValid()) {
            // Draw grounded steel CCTV stanchion pole & base collar so elevated cameras never float
            if (prop.position.y > 0.65f) {
                const float poleH = prop.position.y;
                glm::mat4 baseM = glm::scale(
                    glm::translate(glm::mat4(1.0f), glm::vec3(prop.position.x, 0.12f, prop.position.z)),
                    glm::vec3(0.28f, 0.24f, 0.28f));
                vfx.DrawColoredBox(renderer, baseM, glm::vec4(0.18f, 0.20f, 0.23f, 1.0f), 0.0f);
                glm::mat4 poleM = glm::scale(
                    glm::translate(glm::mat4(1.0f), glm::vec3(prop.position.x, poleH * 0.5f, prop.position.z)),
                    glm::vec3(0.085f, poleH, 0.085f));
                vfx.DrawColoredBox(renderer, poleM, glm::vec4(0.11f, 0.13f, 0.16f, 1.0f), 0.0f);
                glm::mat4 armM = glm::scale(
                    glm::translate(glm::mat4(1.0f), glm::vec3(prop.position.x, prop.position.y - 0.06f, prop.position.z)),
                    glm::vec3(0.22f, 0.07f, 0.22f));
                vfx.DrawColoredBox(renderer, armM, glm::vec4(0.22f, 0.24f, 0.28f, 1.0f), 0.0f);
            }
            const glm::vec3 sz = assets.securityCameraModel.AabbMax() - assets.securityCameraModel.AabbMin();
            const float sc = (prop.halfExtents.y * 2.0f) / std::max(0.05f, sz.y);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), prop.position);
            m = glm::rotate(m, animTimeSec * 0.45f, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(sc));
            m = glm::translate(m, -(assets.securityCameraModel.AabbMin() + assets.securityCameraModel.AabbMax()) * 0.5f);
            renderer.DrawTintedModel(assets.securityCameraModel, m, glm::vec4(1.0f, 0.85f, 0.85f, 1.0f), 0.22f);
        } else {
            glm::mat4 m = glm::translate(glm::mat4(1.0f), prop.position);
            m = glm::scale(m, prop.halfExtents * 2.0f);
            const glm::vec4 col = (prop.kind == 2u)
                ? glm::vec4(0.14f, 0.18f, 0.24f, 1.0f)
                : ((prop.kind == 6u) ? glm::vec4(0.22f, 0.65f, 0.95f, 1.0f) : glm::vec4(0.75f, 0.45f, 0.22f, 1.0f));
            vfx.DrawColoredBox(renderer, m, col, 0.04f);
        }
    }

    for (const auto& lad : worldView.ladders) {
        const float h = std::max(1.0f, lad.topPos.y - lad.bottomPos.y);
        const glm::vec3 mid = (lad.bottomPos + lad.topPos) * 0.5f;
        const int rungs = static_cast<int>(h / 0.36f);
        for (int s = -1; s <= 1; s += 2) {
            glm::mat4 rail = glm::translate(glm::mat4(1.0f), mid + glm::vec3(0.0f, 0.0f, s * 0.26f));
            rail = glm::scale(rail, glm::vec3(0.055f, h, 0.055f));
            vfx.DrawColoredBox(renderer, rail, glm::vec4(0.24f, 0.28f, 0.34f, 1.0f), 0.02f);
        }
        for (int r = 0; r <= rungs; ++r) {
            const float y = lad.bottomPos.y + static_cast<float>(r) * 0.36f;
            glm::mat4 rung = glm::translate(glm::mat4(1.0f), glm::vec3(mid.x, y, mid.z));
            rung = glm::scale(rung, glm::vec3(0.04f, 0.035f, 0.52f));
            vfx.DrawColoredBox(renderer, rung, glm::vec4(0.76f, 0.78f, 0.80f, 1.0f), 0.03f);
        }
    }

    for (const auto& pad : worldView.jumpPads) {
        glm::mat4 base = glm::translate(glm::mat4(1.0f), pad.position + glm::vec3(0.0f, 0.06f, 0.0f));
        base = glm::scale(base, glm::vec3(pad.radius * 1.45f, 0.12f, pad.radius * 1.45f));
        vfx.DrawColoredBox(renderer, base, glm::vec4(0.14f, 0.20f, 0.26f, 1.0f), 0.04f);
        vfx.DrawObjectiveBeacon(renderer, pad.position + glm::vec3(0.0f, 0.08f, 0.0f),
            pad.radius * 0.78f, glm::vec4(0.18f, 0.90f, 0.98f, 0.85f), animTimeSec);
    }

    for (const auto& zip : worldView.ziplines) {
        for (const glm::vec3& endPt : {zip.startPos, zip.endPos}) {
            glm::mat4 post = glm::translate(glm::mat4(1.0f), endPt - glm::vec3(0.0f, 0.75f, 0.0f));
            post = glm::scale(post, glm::vec3(0.16f, 1.50f, 0.16f));
            vfx.DrawColoredBox(renderer, post, glm::vec4(0.32f, 0.36f, 0.42f, 1.0f), 0.04f);
        }
        const glm::vec3 delta = zip.endPos - zip.startPos;
        const float len = glm::length(delta);
        if (len > 0.25f) {
            const glm::vec3 dir = delta / len;
            const float yaw = std::atan2(dir.x, dir.z);
            const float horiz = std::sqrt(dir.x * dir.x + dir.z * dir.z);
            const float pitch = -std::atan2(dir.y, horiz);
            glm::mat4 cable = glm::translate(glm::mat4(1.0f), (zip.startPos + zip.endPos) * 0.5f);
            cable = glm::rotate(cable, yaw, glm::vec3(0.0f, 1.0f, 0.0f));
            cable = glm::rotate(cable, pitch, glm::vec3(1.0f, 0.0f, 0.0f));
            cable = glm::scale(cable, glm::vec3(0.045f, 0.045f, len));
            vfx.DrawColoredBox(renderer, cable, glm::vec4(0.92f, 0.74f, 0.24f, 1.0f), 0.04f);
        }
    }

    if (worldView.hasPowerSwitch) {
        if (assets.powerBoxModel.IsValid()) {
            const glm::vec3 pSz = assets.powerBoxModel.AabbMax() - assets.powerBoxModel.AabbMin();
            const float pScale = 1.35f / std::max({pSz.x, pSz.y, pSz.z, 0.1f});
            glm::mat4 pm = glm::translate(glm::mat4(1.0f), worldView.powerSwitchPos);
            pm = glm::scale(pm, glm::vec3(pScale));
            pm = glm::translate(pm, glm::vec3(
                -(assets.powerBoxModel.AabbMin().x + assets.powerBoxModel.AabbMax().x) * 0.5f,
                -assets.powerBoxModel.AabbMin().y,
                -(assets.powerBoxModel.AabbMin().z + assets.powerBoxModel.AabbMax().z) * 0.5f));
            renderer.DrawModel(assets.powerBoxModel, pm);
        }
        const glm::vec4 bCol = worldView.powerSwitchReady
            ? glm::vec4(0.98f, 0.76f, 0.18f, 0.85f)
            : glm::vec4(0.92f, 0.24f, 0.22f, 0.55f);
        vfx.DrawObjectiveBeacon(renderer, worldView.powerSwitchPos + glm::vec3(0.0f, 0.15f, 0.0f),
            0.55f, bCol, animTimeSec);
    }

    if (worldView.sndBomb.planted) {
        const float pulse = 0.5f + 0.5f * std::sin(animTimeSec * 10.0f);
        if (assets.bombCaseModel.IsValid()) {
            const glm::vec3 bSz = assets.bombCaseModel.AabbMax() - assets.bombCaseModel.AabbMin();
            const float bScale = 0.52f / std::max({bSz.x, bSz.y, bSz.z, 0.05f});
            glm::mat4 bm = glm::translate(glm::mat4(1.0f), worldView.sndBomb.position);
            bm = glm::scale(bm, glm::vec3(bScale));
            bm = glm::translate(bm, glm::vec3(
                -(assets.bombCaseModel.AabbMin().x + assets.bombCaseModel.AabbMax().x) * 0.5f,
                -assets.bombCaseModel.AabbMin().y,
                -(assets.bombCaseModel.AabbMin().z + assets.bombCaseModel.AabbMax().z) * 0.5f));
            renderer.DrawTintedModel(assets.bombCaseModel, bm, glm::vec4(1.0f), 0.2f + 0.8f * pulse);
        } else {
            glm::mat4 bm = glm::translate(glm::mat4(1.0f), worldView.sndBomb.position + glm::vec3(0.0f, 0.14f, 0.0f));
            bm = glm::scale(bm, glm::vec3(0.32f, 0.16f, 0.24f));
            vfx.DrawColoredBox(renderer, bm, glm::vec4(1.0f, 0.18f, 0.12f, 1.0f), 0.6f + 2.5f * pulse);
        }
    }

    if (modeSnap.modeId == "domination" || modeSnap.modeId == "snd") {
        for (const auto& z : worldView.domZones) {
            const glm::vec4 zCol = (z.ownerTeam == 0)
                ? glm::vec4(0.22f, 0.65f, 1.0f, 1.0f)
                : ((z.ownerTeam == 1) ? glm::vec4(1.0f, 0.28f, 0.24f, 1.0f) : glm::vec4(0.95f, 0.78f, 0.22f, 1.0f));
            vfx.DrawObjectiveBeacon(renderer, z.position, z.radius * 0.45f, zCol, animTimeSec);
        }
    } else if ((modeSnap.modeId == "hardpoint" || modeSnap.modeId == "extraction" || modeSnap.modeId == "vip_escort") && modeSnap.hardpointZoneIndex >= 0) {
        const auto& zones = worldView.domZones;
        const size_t idx = (modeSnap.modeId == "vip_escort") ? 0u : static_cast<size_t>(modeSnap.hardpointZoneIndex);
        if (idx < zones.size()) {
            const auto& z = zones[idx];
            const glm::vec4 zCol = (modeSnap.modeId == "vip_escort")
                ? glm::vec4(0.98f, 0.84f, 0.22f, 1.0f)
                : (modeSnap.hardpointContested
                    ? glm::vec4(1.0f, 0.74f, 0.14f, 1.0f)
                    : ((z.ownerTeam == 0)
                        ? glm::vec4(0.22f, 0.85f, 1.0f, 1.0f)
                        : ((z.ownerTeam == 1) ? glm::vec4(1.0f, 0.28f, 0.24f, 1.0f) : glm::vec4(0.98f, 0.82f, 0.26f, 1.0f))));
            vfx.DrawObjectiveBeacon(renderer, z.position, z.radius * 0.55f, zCol, animTimeSec);
            if ((modeSnap.modeId == "extraction" || modeSnap.modeId == "vip_escort") && assets.dropshipLanderModel.IsValid()) {
                const glm::vec3 lSz = assets.dropshipLanderModel.AabbMax() - assets.dropshipLanderModel.AabbMin();
                const float lSc = 4.6f / std::max({lSz.x, lSz.y, lSz.z, 0.1f});
                const float hoverY = 4.2f + std::sin(animTimeSec * 1.4f) * 0.24f;
                glm::mat4 lm = glm::translate(glm::mat4(1.0f), z.position + glm::vec3(0.0f, hoverY, 0.0f));
                lm = glm::rotate(lm, animTimeSec * 0.12f, glm::vec3(0.0f, 1.0f, 0.0f));
                lm = glm::scale(lm, glm::vec3(lSc));
                lm = glm::translate(lm, -(assets.dropshipLanderModel.AabbMin() + assets.dropshipLanderModel.AabbMax()) * 0.5f);
                renderer.DrawTintedModel(assets.dropshipLanderModel, lm, glm::vec4(0.92f, 0.96f, 1.0f, 1.0f), 0.18f, false);
            } else if (assets.fieldRadioModel.IsValid()) {
                const glm::vec3 rSz = assets.fieldRadioModel.AabbMax() - assets.fieldRadioModel.AabbMin();
                const float rSc = 0.56f / std::max(0.08f, rSz.y);
                glm::mat4 rm = glm::translate(glm::mat4(1.0f), z.position);
                rm = glm::rotate(rm, animTimeSec * 0.45f, glm::vec3(0.0f, 1.0f, 0.0f));
                rm = glm::scale(rm, glm::vec3(rSc));
                rm = glm::translate(rm, glm::vec3(
                    -(assets.fieldRadioModel.AabbMin().x + assets.fieldRadioModel.AabbMax().x) * 0.5f,
                    -assets.fieldRadioModel.AabbMin().y,
                    -(assets.fieldRadioModel.AabbMin().z + assets.fieldRadioModel.AabbMax().z) * 0.5f));
                renderer.DrawTintedModel(assets.fieldRadioModel, rm, zCol, 0.35f);
            }
        }
    } else if (modeSnap.modeId == "payload") {
        for (const auto& z : worldView.domZones) {
            const glm::vec4 cCol = (z.ownerTeam == 0)
                ? glm::vec4(0.22f, 0.88f, 0.64f, 1.0f)
                : glm::vec4(0.96f, 0.72f, 0.22f, 1.0f);
            vfx.DrawObjectiveBeacon(renderer, z.position, z.radius * 0.42f, cCol, animTimeSec);
        }
        const glm::vec3 cPos = worldView.flags[0].worldPosition;
        const glm::vec3 cDir = worldView.flags[0].homePosition;
        const float cYaw = std::atan2(cDir.x, cDir.z);
        const engine::renderer::GpuModel& convoyAsset = assets.suvModel.IsValid()
            ? assets.suvModel
            : (assets.copCarModel.IsValid() ? assets.copCarModel : assets.closedCrateModel);
        if (convoyAsset.IsValid()) {
            const glm::vec3 sSz = convoyAsset.AabbMax() - convoyAsset.AabbMin();
            const float cSc = 3.4f / std::max({sSz.x, sSz.z, 0.2f});
            glm::mat4 cm = glm::translate(glm::mat4(1.0f), cPos);
            cm = glm::rotate(cm, cYaw, glm::vec3(0.0f, 1.0f, 0.0f));
            cm = glm::scale(cm, glm::vec3(cSc));
            cm = glm::translate(cm, glm::vec3(
                -(convoyAsset.AabbMin().x + convoyAsset.AabbMax().x) * 0.5f,
                -convoyAsset.AabbMin().y,
                -(convoyAsset.AabbMin().z + convoyAsset.AabbMax().z) * 0.5f));
            const glm::vec4 cTint = modeSnap.hardpointContested
                ? glm::vec4(1.0f, 0.78f, 0.42f, 1.0f)
                : glm::vec4(0.84f, 0.94f, 1.0f, 1.0f);
            renderer.DrawTintedModel(convoyAsset, cm, cTint, 0.16f);
        }
        vfx.DrawObjectiveBeacon(renderer, cPos, 2.2f,
            modeSnap.hardpointContested ? glm::vec4(1.0f, 0.72f, 0.18f, 1.0f) : glm::vec4(0.22f, 0.75f, 1.0f, 1.0f),
            animTimeSec);
    }

    if (modeSnap.modeId == "extraction" && worldView.flags[0].carrierActorId == 0) {
        vfx.DrawObjectiveBeacon(
            renderer, worldView.flags[0].worldPosition, 1.35f, glm::vec4(0.18f, 0.92f, 0.98f, 1.0f), animTimeSec);
    }
    if (modeSnap.modeId == "ctf" && assets.flagModel.IsValid()) {
        const glm::vec3 fSz = assets.flagModel.AabbMax() - assets.flagModel.AabbMin();
        const float fScale = 2.15f / std::max(0.1f, fSz.y);
        for (int f = 0; f < 2; ++f) {
            const auto& fl = worldView.flags[f];
            if (fl.carrierActorId != 0) continue;
            glm::mat4 fm = glm::translate(glm::mat4(1.0f), fl.worldPosition);
            fm = glm::rotate(fm, animTimeSec * 0.6f, glm::vec3(0.0f, 1.0f, 0.0f));
            fm = glm::scale(fm, glm::vec3(fScale));
            fm = glm::translate(fm, glm::vec3(
                -(assets.flagModel.AabbMin().x + assets.flagModel.AabbMax().x) * 0.5f,
                -assets.flagModel.AabbMin().y,
                -(assets.flagModel.AabbMin().z + assets.flagModel.AabbMax().z) * 0.5f));
            const glm::vec4 fCol = (f == 0) ? glm::vec4(0.26f, 0.62f, 1.0f, 1.0f) : glm::vec4(1.0f, 0.28f, 0.26f, 1.0f);
            renderer.DrawTintedModel(assets.flagModel, fm, fCol, 0.25f);
        }
    }

    if (worldView.tacticalPing.active) {
        const glm::vec4 pCol = worldView.tacticalPing.isEnemySpot
            ? glm::vec4(1.0f, 0.26f, 0.22f, 1.0f)
            : glm::vec4(0.22f, 0.88f, 1.0f, 1.0f);
        vfx.DrawObjectiveBeacon(renderer, worldView.tacticalPing.position, 0.75f, pCol, animTimeSec);
    }

    if (worldView.local.scorestreaks.uavRemainingSec > 0.0f && assets.droneModel.IsValid()) {
        const float a = animTimeSec * 0.55f;
        const glm::vec3 dronePos(std::cos(a) * 14.0f, 14.5f + std::sin(a * 2.0f) * 0.6f, std::sin(a) * 14.0f);
        const glm::vec3 dSz = assets.droneModel.AabbMax() - assets.droneModel.AabbMin();
        const float dScale = 1.65f / std::max({dSz.x, dSz.y, dSz.z, 0.1f});
        glm::mat4 dm = glm::translate(glm::mat4(1.0f), dronePos);
        dm = glm::rotate(dm, -a + 1.5708f, glm::vec3(0.0f, 1.0f, 0.0f));
        dm = glm::scale(dm, glm::vec3(dScale));
        dm = glm::translate(dm, -(assets.droneModel.AabbMin() + assets.droneModel.AabbMax()) * 0.5f);
        renderer.DrawTintedModel(assets.droneModel, dm, glm::vec4(1.0f), 0.35f, false);
    }

    if (worldView.reconDroneActive) {
        const engine::renderer::GpuModel& rdModel =
            assets.reconDroneModel.IsValid() ? assets.reconDroneModel : assets.droneModel;
        if (rdModel.IsValid()) {
            const glm::vec3 dSz = rdModel.AabbMax() - rdModel.AabbMin();
            const float dScale = 1.15f / std::max({dSz.x, dSz.y, dSz.z, 0.1f});
            glm::mat4 rm = glm::translate(glm::mat4(1.0f), worldView.reconDronePos);
            rm = glm::rotate(rm, glm::radians(worldView.reconDroneYawDeg), glm::vec3(0.0f, 1.0f, 0.0f));
            rm = glm::scale(rm, glm::vec3(dScale));
            rm = glm::translate(rm, -(rdModel.AabbMin() + rdModel.AabbMax()) * 0.5f);
            const glm::vec4 rdTint = (worldView.reconDroneTeam == 0u)
                ? glm::vec4(0.68f, 0.96f, 1.0f, 1.0f)
                : glm::vec4(1.0f, 0.60f, 0.55f, 1.0f);
            renderer.DrawTintedModel(rdModel, rm, rdTint, 0.32f, false);
        }
    }

    for (const auto& g : worldView.deployableGadgets) {
        const bool isFriendly = (g.ownerTeam == 0u && !modeSnap.teamBased) ? false : (g.ownerTeam == 0u);
        const bool empOffline = g.empDisabledSec > 0.0f;
        const glm::vec4 teamTint = empOffline
            ? glm::vec4(0.32f, 0.48f, 0.65f, 1.0f)
            : ((g.ownerTeam == 0u) ? glm::vec4(0.75f, 0.96f, 1.0f, 1.0f) : glm::vec4(1.0f, 0.72f, 0.66f, 1.0f));
        const glm::vec4 padCol = empOffline
            ? glm::vec4(0.22f, 0.65f, 1.0f, 1.0f)
            : ((g.ownerTeam == 0u) ? glm::vec4(0.20f, 0.88f, 0.64f, 1.0f) : glm::vec4(0.98f, 0.30f, 0.28f, 1.0f));
        (void)isFriendly;

        const engine::renderer::GpuModel* gModel = nullptr;
        float targetHeight = 1.0f;
        float yawRad = glm::radians(g.yawDeg);
        float glow = empOffline ? (0.15f + 0.15f * std::sin(animTimeSec * 18.0f)) : (g.firing ? 0.95f : 0.14f);

        if (g.kind == gameplay::game_modes::GadgetKind::SentryTurret) {
            gModel = &assets.autoTurretModel;
            targetHeight = 1.15f;
        } else if (g.kind == gameplay::game_modes::GadgetKind::BallisticBarricade) {
            gModel = &assets.constructionBarrierModel;
            targetHeight = 1.36f;
        } else if (g.kind == gameplay::game_modes::GadgetKind::TrophyPod) {
            gModel = &assets.trophyPodModel;
            targetHeight = 0.72f;
            yawRad += animTimeSec * (empOffline ? 0.0f : 0.9f);
        } else if (g.kind == gameplay::game_modes::GadgetKind::ClaymoreMine) {
            gModel = &assets.c4Model;
            targetHeight = 0.34f;
        } else if (g.kind == gameplay::game_modes::GadgetKind::MotionSensor) {
            gModel = assets.fieldRadioModel.IsValid() ? &assets.fieldRadioModel : &assets.trophyPodModel;
            targetHeight = 0.56f;
            yawRad += animTimeSec * (empOffline ? 0.0f : 1.6f);
        } else if (g.kind == gameplay::game_modes::GadgetKind::JammerPod) {
            gModel = assets.jammerPodModel.IsValid() ? &assets.jammerPodModel : &assets.fieldRadioModel;
            targetHeight = 0.68f;
            yawRad += animTimeSec * (empOffline ? 0.0f : 1.2f);
        } else if (g.kind == gameplay::game_modes::GadgetKind::TraumaStation) {
            gModel = assets.traumaStationModel.IsValid() ? &assets.traumaStationModel : &assets.medBoxModel;
            targetHeight = 0.78f;
        } else if (g.kind == gameplay::game_modes::GadgetKind::ShockTrap) {
            gModel = &assets.c4Model;
            targetHeight = 0.28f;
        }

        if (g.kind != gameplay::game_modes::GadgetKind::BallisticBarricade) {
            drawPickupPad(g.position, padCol);
        }
        if (gModel && gModel->IsValid()) {
            const glm::vec3 sz = gModel->AabbMax() - gModel->AabbMin();
            const float sc = targetHeight / std::max(0.06f, sz.y);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), g.position);
            m = glm::rotate(m, yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::scale(m, glm::vec3(sc));
            m = glm::translate(m, glm::vec3(
                -(gModel->AabbMin().x + gModel->AabbMax().x) * 0.5f,
                -gModel->AabbMin().y,
                -(gModel->AabbMin().z + gModel->AabbMax().z) * 0.5f));
            renderer.DrawTintedModel(*gModel, m, teamTint, glow);
        } else {
            glm::mat4 box = glm::translate(glm::mat4(1.0f), g.position + glm::vec3(0.0f, targetHeight * 0.5f, 0.0f));
            box = glm::rotate(box, yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            box = glm::scale(box, glm::vec3(0.7f, targetHeight, 0.45f));
            vfx.DrawColoredBox(renderer, box, padCol, glow);
        }
    }

    for (const auto& t : worldView.rangeTargets) {
        const float hpFrac = (t.maxHp > 0.1f) ? std::clamp(t.hp / t.maxHp, 0.0f, 1.0f) : 1.0f;
        const glm::vec4 padCol = t.knockedDown
            ? glm::vec4(0.35f, 0.38f, 0.42f, 1.0f)
            : (t.moving
                ? glm::vec4(0.22f, 0.86f, 0.96f, 1.0f)
                : glm::mix(glm::vec4(1.0f, 0.36f, 0.24f, 1.0f), glm::vec4(0.24f, 0.92f, 0.72f, 1.0f), hpFrac));
        drawPickupPad(t.position, padCol);

        const float yawRad = glm::radians(t.yawDeg);
        const float knockRad = glm::radians(-t.knockAngleDeg);
        if (assets.targetDummyModel.IsValid()) {
            const glm::vec3 sz = assets.targetDummyModel.AabbMax() - assets.targetDummyModel.AabbMin();
            const float sc = 1.76f / std::max(0.06f, sz.y);
            glm::mat4 m = glm::translate(glm::mat4(1.0f), t.position);
            m = glm::rotate(m, yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            m = glm::rotate(m, knockRad, glm::vec3(1.0f, 0.0f, 0.0f));
            m = glm::scale(m, glm::vec3(sc));
            m = glm::translate(m, glm::vec3(
                -(assets.targetDummyModel.AabbMin().x + assets.targetDummyModel.AabbMax().x) * 0.5f,
                -assets.targetDummyModel.AabbMin().y,
                -(assets.targetDummyModel.AabbMin().z + assets.targetDummyModel.AabbMax().z) * 0.5f));
            const glm::vec4 bodyTint = t.knockedDown
                ? glm::vec4(0.45f, 0.48f, 0.52f, 1.0f)
                : glm::vec4(1.0f);
            renderer.DrawTintedModel(assets.targetDummyModel, m, bodyTint, t.knockedDown ? 0.02f : 0.08f);
        } else {
            glm::mat4 box = glm::translate(glm::mat4(1.0f), t.position);
            box = glm::rotate(box, yawRad, glm::vec3(0.0f, 1.0f, 0.0f));
            box = glm::rotate(box, knockRad, glm::vec3(1.0f, 0.0f, 0.0f));
            box = glm::translate(box, glm::vec3(0.0f, 0.88f, 0.0f));
            box = glm::scale(box, glm::vec3(0.68f, 1.72f, 0.14f));
            vfx.DrawColoredBox(renderer, box, padCol, 0.12f);
        }
    }
}

} // namespace game::scene
