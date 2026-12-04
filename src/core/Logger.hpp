/**
 * @file Logger.hpp
 * @brief spdlog wrapper plus the LOG_* macros.
 *
 * @section Threading
 * - get() is safe from any thread, before init() or without it ever running: the
 *   logger cell is a Meyers singleton, and C++11 initialization serializes the
 *   first construction. Early LOG_* calls land on a silent null-sink fallback
 *   rather than racing a namespace-scope static.
 * - get() never lazily calls init(); that lazy path was the race.
 * - init()/shutdown() run on the main thread (Application::init / ~Application).
 */

#pragma once
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wdeprecated-declarations"
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/spdlog.h>
#pragma GCC diagnostic pop
#pragma clang diagnostic pop
#include <memory>
#include <string_view>

namespace vc {

class Logger {
public:
    static void init(std::string_view appName = "chadvis-projectm-qt", bool debug = false);
    static void shutdown();

    /// Process-wide logger. Safe before init(): returns a usable (null-sink)
    /// fallback logger rather than racing a non-atomic static.
    static std::shared_ptr<spdlog::logger>& get();

    // Convenience method to set log level at runtime
    static void setLevel(bool debug) {
        if (auto& logger = get(); logger) {
            logger->set_level(debug ? spdlog::level::debug : spdlog::level::info);
        }
    }

    // Convenience macros below
private:
    struct Holder;
    static Holder& holder();
};

// Use these rather than Logger::get() directly: they add source location.

#define LOG_TRACE(...) SPDLOG_LOGGER_TRACE(vc::Logger::get(), __VA_ARGS__)
#define LOG_DEBUG(...) SPDLOG_LOGGER_DEBUG(vc::Logger::get(), __VA_ARGS__)
#define LOG_INFO(...) SPDLOG_LOGGER_INFO(vc::Logger::get(), __VA_ARGS__)
#define LOG_WARN(...) SPDLOG_LOGGER_WARN(vc::Logger::get(), __VA_ARGS__)
#define LOG_ERROR(...) SPDLOG_LOGGER_ERROR(vc::Logger::get(), __VA_ARGS__)
#define LOG_CRITICAL(...) SPDLOG_LOGGER_CRITICAL(vc::Logger::get(), __VA_ARGS__)

} // namespace vc
