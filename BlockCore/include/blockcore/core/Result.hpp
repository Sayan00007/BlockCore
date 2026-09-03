#pragma once

// ==============================================================================
// BlockCore — Result<T, E> Monadic Error Type
// Replaces raw return codes and minimizes exception-based control flow.
// Uses std::expected (C++23) when available, otherwise a custom implementation.
// ==============================================================================

#include <cstdint>
#include <expected>
#include <string>
#include <string_view>

namespace blockchain {

// ==============================================================================
// Error Categories
// ==============================================================================

enum class ErrorCode : std::uint16_t {
    // --- General (0xx) ---
    kSuccess              = 0,
    kUnknown              = 1,
    kInvalidArgument      = 2,
    kNotFound             = 3,
    kAlreadyExists        = 4,
    kNotImplemented       = 5,

    // --- Serialization (1xx) ---
    kSerializationFailed  = 100,
    kDeserializationFailed = 101,
    kBufferTooSmall       = 102,
    kInvalidMagicBytes    = 103,
    kChecksumMismatch     = 104,
    kPayloadTooLarge      = 105,

    // --- Crypto (2xx) ---
    kHashMismatch         = 200,
    kInvalidSignature     = 201,
    kInvalidPublicKey     = 202,
    kSigningFailed        = 203,

    // --- Consensus (3xx) ---
    kInvalidBlock         = 300,
    kInvalidBlockHeader   = 301,
    kInvalidMerkleRoot    = 302,
    kInvalidDifficulty    = 303,
    kInvalidTimestamp      = 304,
    kInvalidPrevHash      = 305,
    kDuplicateBlock       = 306,
    kOrphanBlock          = 307,
    kInsufficientPoW      = 308,
    kInvalidCoinbase      = 309,

    // --- Transaction (4xx) ---
    kInvalidTransaction   = 400,
    kDoubleSpend          = 401,
    kInsufficientFunds    = 402,
    kInvalidTxInput       = 403,
    kInvalidTxOutput      = 404,
    kTxTooLarge           = 405,
    kMempoolFull          = 406,

    // --- Network (5xx) ---
    kConnectionFailed     = 500,
    kConnectionTimeout    = 501,
    kPeerBanned           = 502,
    kHandshakeFailed      = 503,
    kProtocolViolation    = 504,
    kMaxPeersReached      = 505,

    // --- Storage (6xx) ---
    kStorageReadFailed    = 600,
    kStorageWriteFailed   = 601,
    kCorruptedData        = 602,
    kWALRecoveryFailed    = 603,
};

// ==============================================================================
// Error Type (value type, cheap to copy)
// ==============================================================================

class Error {
public:
    constexpr Error() noexcept
        : code_(ErrorCode::kSuccess) {}

    constexpr explicit Error(ErrorCode code) noexcept
        : code_(code) {}

    Error(ErrorCode code, std::string message) noexcept
        : code_(code), message_(std::move(message)) {}

    Error(ErrorCode code, std::string_view message)
        : code_(code), message_(message) {}

    // --- Accessors ---

    [[nodiscard]] constexpr auto code() const noexcept -> ErrorCode {
        return code_;
    }

    [[nodiscard]] auto message() const noexcept -> std::string_view {
        return message_;
    }

    [[nodiscard]] constexpr auto isOk() const noexcept -> bool {
        return code_ == ErrorCode::kSuccess;
    }

    [[nodiscard]] constexpr explicit operator bool() const noexcept {
        return !isOk();  // true = error exists
    }

    // --- Comparison ---

    constexpr auto operator==(const Error& other) const noexcept -> bool {
        return code_ == other.code_;
    }

    constexpr auto operator==(ErrorCode code) const noexcept -> bool {
        return code_ == code;
    }

    // --- Factory helpers ---

    [[nodiscard]] static constexpr auto ok() noexcept -> Error {
        return Error{};
    }

    [[nodiscard]] static auto make(ErrorCode code, std::string message = {}) -> Error {
        return Error{code, std::move(message)};
    }

private:
    ErrorCode   code_;
    std::string message_;
};

// ==============================================================================
// Result<T, E> — Monadic error propagation
// ==============================================================================

/// Primary result type: Result<T> = std::expected<T, Error>
template <typename T>
using Result = std::expected<T, Error>;

/// Void result (for operations that succeed or fail with no return value)
using VoidResult = std::expected<void, Error>;

// ==============================================================================
// Helper: create error results concisely
// ==============================================================================

/// Create an unexpected error result
[[nodiscard]] inline auto makeError(ErrorCode code, std::string message = {})
    -> std::unexpected<Error> {
    return std::unexpected<Error>(Error{code, std::move(message)});
}

}  // namespace blockchain
