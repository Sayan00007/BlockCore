#pragma once

// ==============================================================================
// BlockCore — Internal Serialization Utilities
// ==============================================================================
//
// Little-endian read/write helpers and Bitcoin-style CompactSize encoding.
// This header is INTERNAL (not in include/) — used only by .cpp implementations.
//
// All read operations return Result<T> for safe deserialization with bounds checks.
//
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"

#include <algorithm>
#include <cstdint>
#include <cstring>
#include <span>
#include <type_traits>
#include <utility>

namespace blockchain::core::detail {

// ==============================================================================
// Little-Endian Write Helpers
// ==============================================================================

/// Write an integer in little-endian byte order to the buffer
template <typename T>
    requires std::is_integral_v<T>
inline void writeLE(ByteVec& buffer, T value) {
    static_assert(std::is_integral_v<T>, "writeLE requires integral type");

    const auto size = sizeof(T);
    const auto offset = buffer.size();
    buffer.resize(offset + size);

    // On little-endian platforms (x86, ARM64), this is a direct copy.
    // For portability, we serialize byte-by-byte.
    for (std::size_t i = 0; i < size; ++i) {
        buffer[offset + i] = static_cast<Byte>((value >> (i * 8)) & 0xFF);
    }
}

/// Write raw bytes to the buffer
inline void writeBytes(ByteVec& buffer, ByteSpan data) {
    const auto offset = buffer.size();
    buffer.resize(offset + data.size());
    std::memcpy(buffer.data() + offset, data.data(), data.size());
}

/// Write a fixed-size byte array (Hash256, etc.) to the buffer
template <std::size_t N>
inline void writeArray(ByteVec& buffer, const std::array<Byte, N>& arr) {
    writeBytes(buffer, ByteSpan{arr.data(), arr.size()});
}

// ==============================================================================
// Little-Endian Read Helpers
// ==============================================================================

/// Read an integer in little-endian byte order from a span at the given offset.
/// Advances the offset past the read value.
/// Returns an error if there are insufficient bytes.
template <typename T>
    requires std::is_integral_v<T>
[[nodiscard]] inline auto readLE(ByteSpan data, std::size_t& offset) -> Result<T> {
    static_assert(std::is_integral_v<T>, "readLE requires integral type");

    const auto size = sizeof(T);
    if (offset + size > data.size()) {
        return makeError(ErrorCode::kBufferTooSmall,
                         "readLE: need " + std::to_string(size) +
                         " bytes at offset " + std::to_string(offset) +
                         ", but only " + std::to_string(data.size() - offset) + " available");
    }

    std::uint64_t value = 0;
    for (std::size_t i = 0; i < size; ++i) {
        std::uint64_t shifted = static_cast<std::uint64_t>(static_cast<std::uint8_t>(data[offset + i])) << (i * 8);
        value |= shifted;
    }

    offset += size;
    return static_cast<T>(value);
}

/// Read exactly N bytes from a span at the given offset into a fixed-size array.
/// Advances the offset.
template <std::size_t N>
[[nodiscard]] inline auto readArray(ByteSpan data, std::size_t& offset) -> Result<std::array<Byte, N>> {
    if (offset + N > data.size()) {
        return makeError(ErrorCode::kBufferTooSmall,
                         "readArray: need " + std::to_string(N) +
                         " bytes at offset " + std::to_string(offset));
    }

    std::array<Byte, N> result{};
    std::memcpy(result.data(), data.data() + offset, N);
    offset += N;
    return result;
}

/// Read a variable number of bytes from a span at the given offset into a ByteVec.
/// Advances the offset.
[[nodiscard]] inline auto readBytes(ByteSpan data, std::size_t count, std::size_t& offset) -> Result<ByteVec> {
    if (offset + count > data.size()) {
        return makeError(ErrorCode::kBufferTooSmall,
                         "readBytes: need " + std::to_string(count) +
                         " bytes at offset " + std::to_string(offset));
    }

    ByteVec result(count);
    std::memcpy(result.data(), data.data() + offset, count);
    offset += count;
    return result;
}

// ==============================================================================
// Bitcoin-Style CompactSize Encoding
// ==============================================================================
//
// Value range          | Encoding
// ---------------------|----------------------------------------------------
// 0 – 252             | 1 byte:  value as uint8
// 253 – 0xFFFF        | 3 bytes: 0xFD + uint16_t LE
// 0x10000 – 0xFFFFFFFF| 5 bytes: 0xFE + uint32_t LE
// 0x100000000+        | 9 bytes: 0xFF + uint64_t LE
//
// ==============================================================================

/// Write a CompactSize-encoded unsigned integer to the buffer
inline void writeCompactSize(ByteVec& buffer, std::uint64_t value) {
    if (value < 253) {
        buffer.push_back(static_cast<Byte>(value));
    } else if (value <= 0xFFFF) {
        buffer.push_back(static_cast<Byte>(0xFD));
        writeLE<std::uint16_t>(buffer, static_cast<std::uint16_t>(value));
    } else if (value <= 0xFFFFFFFF) {
        buffer.push_back(static_cast<Byte>(0xFE));
        writeLE<std::uint32_t>(buffer, static_cast<std::uint32_t>(value));
    } else {
        buffer.push_back(static_cast<Byte>(0xFF));
        writeLE<std::uint64_t>(buffer, value);
    }
}

/// Read a CompactSize-encoded unsigned integer from a span at the given offset.
/// Advances the offset.
[[nodiscard]] inline auto readCompactSize(ByteSpan data, std::size_t& offset) -> Result<std::uint64_t> {
    if (offset >= data.size()) {
        return makeError(ErrorCode::kBufferTooSmall, "readCompactSize: no data at offset");
    }

    const auto first = static_cast<std::uint8_t>(data[offset]);
    offset += 1;

    if (first < 253) {
        return static_cast<std::uint64_t>(first);
    } else if (first == 0xFD) {
        auto val = readLE<std::uint16_t>(data, offset);
        if (!val) return std::unexpected(val.error());
        if (*val < 253) {
            return makeError(ErrorCode::kDeserializationFailed,
                             "readCompactSize: non-canonical encoding");
        }
        return static_cast<std::uint64_t>(*val);
    } else if (first == 0xFE) {
        auto val = readLE<std::uint32_t>(data, offset);
        if (!val) return std::unexpected(val.error());
        if (*val < 0x10000u) {
            return makeError(ErrorCode::kDeserializationFailed,
                             "readCompactSize: non-canonical encoding");
        }
        return static_cast<std::uint64_t>(*val);
    } else {  // 0xFF
        auto val = readLE<std::uint64_t>(data, offset);
        if (!val) return std::unexpected(val.error());
        if (*val < 0x100000000ULL) {
            return makeError(ErrorCode::kDeserializationFailed,
                             "readCompactSize: non-canonical encoding");
        }
        return *val;
    }
}

/// Return the encoded size of a CompactSize value (without actually encoding)
[[nodiscard]] inline constexpr auto compactSizeLength(std::uint64_t value) noexcept -> std::size_t {
    if (value < 253) return 1;
    if (value <= 0xFFFF) return 3;
    if (value <= 0xFFFFFFFF) return 5;
    return 9;
}

}  // namespace blockchain::core::detail
