// ==============================================================================
// BlockCore — Logger Implementation (spdlog backend)
// ==============================================================================

#include "blockcore/util/Logger.hpp"

#include <spdlog/spdlog.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/async.h>

#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace blockchain::util {

// ==============================================================================
// Impl (pimpl)
// ==============================================================================

struct Logger::Impl {
    std::shared_ptr<spdlog::logger> logger;
    LogLevel current_level{LogLevel::kInfo};
    bool initialized{false};
};

// ==============================================================================
// spdlog level mapping
// ==============================================================================

namespace {

auto toSpdlogLevel(LogLevel level) -> spdlog::level::level_enum {
    switch (level) {
        case LogLevel::kTrace: return spdlog::level::trace;
        case LogLevel::kDebug: return spdlog::level::debug;
        case LogLevel::kInfo:  return spdlog::level::info;
        case LogLevel::kWarn:  return spdlog::level::warn;
        case LogLevel::kError: return spdlog::level::err;
        case LogLevel::kFatal: return spdlog::level::critical;
        case LogLevel::kOff:   return spdlog::level::off;
    }
    return spdlog::level::info;
}

}  // namespace

// ==============================================================================
// Logger
// ==============================================================================

Logger::Logger() : impl_(std::make_unique<Impl>()) {}
Logger::~Logger() { shutdown(); }

auto Logger::instance() -> Logger& {
    static Logger logger;
    return logger;
}

void Logger::initialize(std::string_view log_dir,
                         bool console,
                         LogLevel level) {
    if (impl_->initialized) return;

    std::vector<spdlog::sink_ptr> sinks;

    if (console) {
        sinks.push_back(std::make_shared<spdlog::sinks::stdout_color_sink_mt>());
    }

    if (!log_dir.empty()) {
        namespace fs = std::filesystem;
        auto dir = fs::path(log_dir);
        if (!fs::exists(dir)) {
            fs::create_directories(dir);
        }
        auto log_file = dir / "blockcore.log";
        // 10 MB max, 3 rotated files
        sinks.push_back(std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            log_file.string(), 10 * 1024 * 1024, 3));
    }

    impl_->logger = std::make_shared<spdlog::logger>(
        "blockcore", sinks.begin(), sinks.end());

    impl_->logger->set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%^%l%$] [%t] %v");
    impl_->logger->set_level(toSpdlogLevel(level));
    impl_->current_level = level;
    impl_->initialized = true;

    spdlog::register_logger(impl_->logger);
}

void Logger::shutdown() {
    if (impl_ && impl_->initialized) {
        if (impl_->logger) {
            impl_->logger->flush();
        }
        impl_->initialized = false;
    }
}

void Logger::setLevel(LogLevel level) noexcept {
    impl_->current_level = level;
    if (impl_->initialized) {
        impl_->logger->set_level(toSpdlogLevel(level));
    }
}

auto Logger::level() const noexcept -> LogLevel {
    return impl_->current_level;
}

void Logger::log(LogLevel level, std::string_view msg,
                  std::source_location loc) {
    if (!impl_->initialized) return;
    if (level < impl_->current_level) return;

    // Format: [file:line] message
    std::string formatted = std::string("[") + loc.file_name() + ":" +
                            std::to_string(loc.line()) + "] " + std::string(msg);
    impl_->logger->log(toSpdlogLevel(level), "{}", formatted);
}

void Logger::trace(std::string_view msg, std::source_location loc) {
    log(LogLevel::kTrace, msg, loc);
}

void Logger::debug(std::string_view msg, std::source_location loc) {
    log(LogLevel::kDebug, msg, loc);
}

void Logger::info(std::string_view msg, std::source_location loc) {
    log(LogLevel::kInfo, msg, loc);
}

void Logger::warn(std::string_view msg, std::source_location loc) {
    log(LogLevel::kWarn, msg, loc);
}

void Logger::error(std::string_view msg, std::source_location loc) {
    log(LogLevel::kError, msg, loc);
}

void Logger::fatal(std::string_view msg, std::source_location loc) {
    log(LogLevel::kFatal, msg, loc);
}

void Logger::flush() {
    if (impl_->initialized) {
        impl_->logger->flush();
    }
}

}  // namespace blockchain::util
