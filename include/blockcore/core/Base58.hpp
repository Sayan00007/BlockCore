#pragma once

#include <string>
#include <vector>
#include <span>
#include <cstdint>
#include "blockcore/core/Result.hpp"

namespace blockchain::core {

/// Encodes a byte sequence into a Base58 string.
/// @param data The byte data to encode
/// @return The Base58 encoded string
[[nodiscard]] auto encodeBase58(std::span<const std::uint8_t> data) -> std::string;

/// Decodes a Base58 string into a byte sequence.
/// @param str The Base58 string
/// @return The decoded bytes, or an error if invalid format
[[nodiscard]] auto decodeBase58(std::string_view str) -> Result<std::vector<std::uint8_t>>;

/// Encodes a byte sequence into a Base58Check string.
/// Base58Check appends a 4-byte checksum (first 4 bytes of double-SHA256) before encoding.
/// @param data The byte data to encode
/// @return The Base58Check encoded string
[[nodiscard]] auto encodeBase58Check(std::span<const std::uint8_t> data) -> std::string;

/// Decodes a Base58Check string into a byte sequence.
/// Validates the 4-byte checksum.
/// @param str The Base58Check string
/// @return The decoded bytes (without checksum), or an error if invalid format or checksum mismatch
[[nodiscard]] auto decodeBase58Check(std::string_view str) -> Result<std::vector<std::uint8_t>>;

}  // namespace blockchain::core
