#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>

#include "engine/assets/GltfLoader.hpp"
#include "engine/core/Config.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"
#include "engine/renderer/Camera.hpp"

#include <glm/gtc/matrix_access.hpp>

using Catch::Approx;

TEST_CASE("Vfs resolves and reads engine configuration", "[core][config]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    const auto cfg = engine::core::ConfigLoader::LoadEngineConfig("config/engine.json");
    REQUIRE(cfg.windowWidth >= 640);
    REQUIRE(cfg.windowHeight >= 480);
    REQUIRE(cfg.initialModel == "models/props/tactical_crate.glb");
}

TEST_CASE("GltfLoader loads tactical_crate.glb with textures and bounds", "[assets][gltf]") {
    engine::core::Log::Init();
    engine::core::Vfs::Init();

    auto model = engine::assets::GltfLoader::LoadFromVfs("models/props/tactical_crate.glb");
    REQUIRE(model.has_value());
    REQUIRE(model->instances.size() == 4);
    REQUIRE(model->materials.size() == 3);
    REQUIRE(model->textures.size() == 2);
    REQUIRE(model->totalVertices == 4 * 24);
    REQUIRE(model->totalIndices == 4 * 36);
    REQUIRE(model->aabbMax.x > model->aabbMin.x);
    REQUIRE(model->aabbMax.y > model->aabbMin.y);
    REQUIRE(model->aabbMax.z > model->aabbMin.z);
}

TEST_CASE("Camera produces valid view and projection matrices", "[renderer][camera]") {
    engine::renderer::Camera cam;
    cam.SetPosition(glm::vec3(0.0f, 2.0f, 5.0f));
    cam.LookAt(glm::vec3(0.0f, 0.0f, 0.0f));
    cam.SetPerspective(60.0f, 0.1f, 200.0f);

    const glm::vec3 fwd = cam.Forward();
    REQUIRE(glm::length(fwd) == Approx(1.0f).margin(1e-4f));
    REQUIRE(fwd.z < 0.0f);
    REQUIRE(fwd.y < 0.0f);

    const glm::mat4 view = cam.ViewMatrix();
    const glm::mat4 projZo = cam.ProjectionMatrix(16.0f / 9.0f, false);
    const glm::mat4 projNo = cam.ProjectionMatrix(16.0f / 9.0f, true);

    // Origin should be in front of camera in view space (-Z)
    const glm::vec4 originView = view * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f);
    REQUIRE(originView.z < 0.0f);

    // Clip space W should be positive for point in front
    const glm::vec4 clipZo = projZo * originView;
    const glm::vec4 clipNo = projNo * originView;
    REQUIRE(clipZo.w > 0.0f);
    REQUIRE(clipNo.w > 0.0f);
    REQUIRE((clipZo.z / clipZo.w) >= 0.0f);
    REQUIRE((clipZo.z / clipZo.w) <= 1.0f);
    REQUIRE((clipNo.z / clipNo.w) >= -1.0f);
    REQUIRE((clipNo.z / clipNo.w) <= 1.0f);
}
