// Stub — Phase 5+ implementation
#include "blockcore/util/Logger.hpp"

namespace blockchain::util {

struct Logger::Impl {};

Logger::Logger() : impl_(std::make_unique<Impl>()) {}
Logger::~Logger() = default;

auto Logger::instance() -> Logger& {
    static Logger logger;
    return logger;
}

void Logger::initialize(std::string_view, bool, LogLevel) {}
void Logger::shutdown() {}
void Logger::setLevel(LogLevel level) noexcept { (void)level; }
auto Logger::level() const noexcept -> LogLevel { return LogLevel::kInfo; }
void Logger::trace(std::string_view, std::source_location) {}
void Logger::debug(std::string_view, std::source_location) {}
void Logger::info(std::string_view, std::source_location) {}
void Logger::warn(std::string_view, std::source_location) {}
void Logger::error(std::string_view, std::source_location) {}
void Logger::fatal(std::string_view, std::source_location) {}
void Logger::log(LogLevel, std::string_view, std::source_location) {}
void Logger::flush() {}

}  // namespace blockchain::util
