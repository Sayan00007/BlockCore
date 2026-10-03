#pragma once

// ==============================================================================
// BlockCore — Common Type Definitions & Aliases
// ==============================================================================

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>
#include <cstring>

namespace blockchain {

// ==============================================================================
// Byte Types
// ==============================================================================

using Byte     = std::byte;
using ByteVec  = std::vector<Byte>;
using ByteSpan = std::span<const Byte>;

// ==============================================================================
// Hash Types (SHA-256 = 32 bytes)
// ==============================================================================

inline constexpr std::size_t kHashSize = 32;

using Hash256 = std::array<Byte, kHashSize>;

/// The null hash (all zeros) — used as the genesis block's prev_hash
inline constexpr Hash256 kNullHash{};

struct Hash256Hash {
    auto operator()(const Hash256& hash) const noexcept -> std::size_t {
        std::size_t result = 0;
        std::memcpy(&result, hash.data(), sizeof(result));
        return result;
    }
};

// ==============================================================================
// Block & Transaction Identifiers
// ==============================================================================

/// Block height (0 = genesis)
using BlockHeight = std::uint64_t;

/// Block version field
using BlockVersion = std::uint32_t;

/// Difficulty target (compact representation, Bitcoin-style)
using DifficultyTarget = std::uint32_t;

/// Nonce for Proof-of-Work
using Nonce = std::uint64_t;

// ==============================================================================
// Privacy & Cryptography Types (Confidential Transactions & Ring Signatures)
// ==============================================================================

/// Pedersen Commitment (33 bytes: 1 byte sign + 32 bytes X-coordinate)
using PedersenCommitment = std::array<Byte, 33>;

/// Key Image (32 bytes) — used to prevent double spending in Ring Signatures
using KeyImage = std::array<Byte, 32>;

/// Range Proof (Bulletproofs) — variable length, typically ~675 bytes
using Bulletproof = ByteVec;

/// Ring Signature — variable length, containing multiple signature components
using RingSignature = ByteVec;

/// Unix timestamp in seconds
using Timestamp = std::uint64_t;

/// Satoshi-equivalent value type (smallest unit, no floating point)
using Amount = std::int64_t;

/// Transaction output index within a transaction
using OutputIndex = std::uint32_t;

/// Public Key (ECDSA, compressed or uncompressed)
using PublicKey = ByteVec;

// ==============================================================================
// Network Constants
// ==============================================================================

/// Wire protocol magic bytes (ASCII "BLKC")
inline constexpr std::array<Byte, 4> kMagicBytes{
    Byte{0x42}, Byte{0x4C}, Byte{0x4B}, Byte{0x43}
};

/// Maximum payload size in a single wire packet (16 MB)
inline constexpr std::uint32_t kMaxPayloadSize = 16 * 1024 * 1024;

/// Default P2P port
inline constexpr std::uint16_t kDefaultP2PPort = 9333;

/// Default RPC port
inline constexpr std::uint16_t kDefaultRPCPort = 9332;

/// Protocol version
inline constexpr std::uint32_t kProtocolVersion = 1;

// ==============================================================================
// Consensus Constants
// ==============================================================================

/// Target block interval (seconds)
inline constexpr Timestamp kTargetBlockInterval = 600;  // 10 minutes

/// Difficulty retarget epoch (number of blocks)
inline constexpr BlockHeight kRetargetEpoch = 2016;

/// Initial mining reward (in smallest units)
inline constexpr Amount kInitialBlockReward = 1'0000'0000;  // 1 coin × 10^8

/// Halving interval (blocks)
inline constexpr BlockHeight kHalvingInterval = 210'000;

/// Maximum block size in bytes (1 MB)
inline constexpr std::size_t kMaxBlockSize = 8 * 1024 * 1024;

/// Coinbase maturity (blocks before coinbase output is spendable)
inline constexpr BlockHeight kCoinbaseMaturity = 100;

// ==============================================================================
// Serialization Helpers
// ==============================================================================

/// Concept: Types that can be serialized to a byte vector
template <typename T>
concept Serializable = requires(const T& obj, ByteVec& buf) {
    { obj.serialize(buf) } -> std::same_as<void>;
};

/// Concept: Types that can be deserialized from a byte span
template <typename T>
concept Deserializable = requires(ByteSpan data) {
    { T::deserialize(data) };  // Returns Result<T, Error> (defined in Result.hpp)
};

}  // namespace blockchain
