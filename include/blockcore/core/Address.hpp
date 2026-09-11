#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"
#include <string>
#include <string_view>
#include <span>
#include <array>

namespace blockchain::core {

/// 20-byte hash of a public key (double-SHA256 truncated to 20 bytes for BXC)
using PubKeyHash = std::array<Byte, 20>;

/// Represents a BlockCoin (BXC) receiving address
class Address {
public:
    /// Constructs an empty (invalid) address
    Address() = default;

    /// Constructs an address from a 20-byte PubKeyHash
    explicit Address(const PubKeyHash& pubkey_hash);

    /// Constructs an address from a raw public key (computes the hash)
    static auto fromPublicKey(ByteSpan pubkey) -> Address;

    /// Parses a Base58Check encoded address string
    static auto fromString(std::string_view base58_str) -> Result<Address>;

    /// Returns the Base58Check encoded representation of the address
    [[nodiscard]] auto toString() const -> std::string;

    /// Returns the raw 20-byte PubKeyHash
    [[nodiscard]] auto getHash() const -> const PubKeyHash& { return hash_; }

    auto operator==(const Address& other) const -> bool { return hash_ == other.hash_; }
    auto operator!=(const Address& other) const -> bool { return hash_ != other.hash_; }

private:
    PubKeyHash hash_{};
};

} // namespace blockchain::core
