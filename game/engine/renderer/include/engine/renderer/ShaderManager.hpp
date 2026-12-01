#pragma once

#include <bgfx/bgfx.h>
#include <string>

namespace engine::renderer {

class ShaderManager {
public:
    /// Returns shader subfolder name for the active bgfx renderer backend.
    [[nodiscard]] static std::string BackendShaderFolder();

    /// Loads a compiled shader binary (.bin) via Vfs for the active backend.
    [[nodiscard]] static bgfx::ShaderHandle LoadShader(const std::string& shaderName);

    /// Loads vertex + fragment shader pair and creates a bgfx program.
    [[nodiscard]] static bgfx::ProgramHandle LoadProgram(
        const std::string& vsName,
        const std::string& fsName);
};

} // namespace engine::renderer
