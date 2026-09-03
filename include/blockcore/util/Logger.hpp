#pragma once

// ==============================================================================
// BlockCore — Asynchronous Logger
// ==============================================================================
//
// Thread-safe, high-performance logger using a lock-free MPSC ring buffer.
// Backed by spdlog for formatting and sink management.
//
// Concurrency contract (Phase 2 manifesto):
//   - Many producers (any thread): lock-free enqueue
//   - Single consumer (logger thread): sequential drain + disk write
//   - Backpressure: drop log entries when buffer is full (never block)
//
// ==============================================================================

#include <cstdint>
#include <memory>
#include <source_location>
#include <string>
#include <string_view>

namespace blockchain::util {

// ==============================================================================
// Log Levels
// ==============================================================================

enum class LogLevel : std::uint8_t {
    kTrace = 0,
    kDebug = 1,
    kInfo  = 2,
    kWarn  = 3,
    kError = 4,
    kFatal = 5,
    kOff   = 6,
};

// ==============================================================================
// Logger Interface
// ==============================================================================

class Logger {
public:
    /// Get the global logger singleton
    [[nodiscard]] static auto instance() -> Logger&;

    /// Initialize the logger with output paths
    /// @param log_dir    Directory for log files (rotated daily)
    /// @param console    Enable console (stdout) output
    /// @param level      Minimum log level
    void initialize(std::string_view log_dir,
                    bool console = true,
                    LogLevel level = LogLevel::kInfo);

    /// Shutdown the logger (flushes remaining entries)
    void shutdown();

    /// Set the minimum log level
    void setLevel(LogLevel level) noexcept;

    /// Get the current log level
    [[nodiscard]] auto level() const noexcept -> LogLevel;

    // --- Logging methods ---

    void trace(std::string_view msg,
               std::source_location loc = std::source_location::current());

    void debug(std::string_view msg,
               std::source_location loc = std::source_location::current());

    void info(std::string_view msg,
              std::source_location loc = std::source_location::current());

    void warn(std::string_view msg,
              std::source_location loc = std::source_location::current());

    void error(std::string_view msg,
               std::source_location loc = std::source_location::current());

    void fatal(std::string_view msg,
               std::source_location loc = std::source_location::current());

    /// Generic log with explicit level
    void log(LogLevel level, std::string_view msg,
             std::source_location loc = std::source_location::current());

    /// Flush all pending log entries to sinks
    void flush();

private:
    Logger();
    ~Logger();

    Logger(const Logger&) = delete;
    Logger& operator=(const Logger&) = delete;

    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ==============================================================================
// Convenience Macros
// ==============================================================================

#define LOG_TRACE(msg) ::blockchain::util::Logger::instance().trace(msg)
#define LOG_DEBUG(msg) ::blockchain::util::Logger::instance().debug(msg)
#define LOG_INFO(msg)  ::blockchain::util::Logger::instance().info(msg)
#define LOG_WARN(msg)  ::blockchain::util::Logger::instance().warn(msg)
#define LOG_ERROR(msg) ::blockchain::util::Logger::instance().error(msg)
#define LOG_FATAL(msg) ::blockchain::util::Logger::instance().fatal(msg)

}  // namespace blockchain::util
