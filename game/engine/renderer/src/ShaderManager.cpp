#include "engine/renderer/ShaderManager.hpp"
#include "engine/core/Log.hpp"
#include "engine/core/Vfs.hpp"

#include <vector>

namespace engine::renderer {

std::string ShaderManager::BackendShaderFolder() {
    switch (bgfx::getRendererType()) {
    case bgfx::RendererType::Direct3D11:
    case bgfx::RendererType::Direct3D12:
        return "dx11";
    case bgfx::RendererType::Vulkan:
        return "spirv";
    case bgfx::RendererType::OpenGLES:
        return "essl";
    case bgfx::RendererType::OpenGL:
        return "glsl";
    default:
        return "dx11";
    }
}

bgfx::ShaderHandle ShaderManager::LoadShader(const std::string& shaderName) {
    const std::string relPath = "shaders/compiled/" + BackendShaderFolder() + "/" + shaderName + ".bin";
    std::vector<uint8_t> bytes;
    if (!engine::core::Vfs::ReadBinary(relPath, bytes) || bytes.empty()) {
        ENGINE_ERROR("ShaderManager: failed to load shader '{}'", relPath);
        return BGFX_INVALID_HANDLE;
    }

    const bgfx::Memory* mem = bgfx::copy(bytes.data(), static_cast<uint32_t>(bytes.size()));
    bgfx::ShaderHandle handle = bgfx::createShader(mem);
    if (bgfx::isValid(handle)) {
        bgfx::setName(handle, shaderName.c_str());
    } else {
        ENGINE_ERROR("ShaderManager: bgfx::createShader failed for '{}'", relPath);
    }
    return handle;
}

bgfx::ProgramHandle ShaderManager::LoadProgram(
    const std::string& vsName,
    const std::string& fsName) {
    bgfx::ShaderHandle vs = LoadShader(vsName);
    bgfx::ShaderHandle fs = LoadShader(fsName);
    if (!bgfx::isValid(vs) || !bgfx::isValid(fs)) {
        if (bgfx::isValid(vs)) {
            bgfx::destroy(vs);
        }
        if (bgfx::isValid(fs)) {
            bgfx::destroy(fs);
        }
        return BGFX_INVALID_HANDLE;
    }
    return bgfx::createProgram(vs, fs, true);
}

} // namespace engine::renderer
