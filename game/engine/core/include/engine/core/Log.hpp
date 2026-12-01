#pragma once

#include <memory>
#include <spdlog/spdlog.h>

namespace engine::core {

class Log {
public:
    static void Init();
    static void Shutdown();
    static std::shared_ptr<spdlog::logger>& GetLogger() { return s_logger; }

private:
    static std::shared_ptr<spdlog::logger> s_logger;
};

} // namespace engine::core

#define ENGINE_TRACE(...) ::engine::core::Log::GetLogger()->trace(__VA_ARGS__)
#define ENGINE_DEBUG(...) ::engine::core::Log::GetLogger()->debug(__VA_ARGS__)
#define ENGINE_INFO(...)  ::engine::core::Log::GetLogger()->info(__VA_ARGS__)
#define ENGINE_WARN(...)  ::engine::core::Log::GetLogger()->warn(__VA_ARGS__)
#define ENGINE_ERROR(...) ::engine::core::Log::GetLogger()->error(__VA_ARGS__)
#define ENGINE_FATAL(...) ::engine::core::Log::GetLogger()->critical(__VA_ARGS__)
