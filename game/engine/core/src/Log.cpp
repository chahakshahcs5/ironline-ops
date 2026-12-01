#include "engine/core/Log.hpp"

#include <spdlog/sinks/stdout_color_sinks.h>
#ifdef __ANDROID__
#include <spdlog/sinks/android_sink.h>
#endif

namespace engine::core {

std::shared_ptr<spdlog::logger> Log::s_logger;

void Log::Init() {
    if (s_logger) {
        return;
    }
#ifdef __ANDROID__
    auto sink = std::make_shared<spdlog::sinks::android_sink_mt>("FPS_ENGINE");
#else
    auto sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
#endif
    sink->set_pattern("[%H:%M:%S.%e] [%^%l%$] %v");
    s_logger = std::make_shared<spdlog::logger>("ENGINE", sink);
    spdlog::register_logger(s_logger);
    s_logger->set_level(spdlog::level::debug);
    s_logger->flush_on(spdlog::level::warn);
}

void Log::Shutdown() {
    if (s_logger) {
        s_logger->flush();
        spdlog::drop("ENGINE");
        s_logger.reset();
    }
}

} // namespace engine::core
