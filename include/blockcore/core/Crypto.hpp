#pragma once

// ==============================================================================
// BlockCore — Cryptographic Primitives Interface
// ==============================================================================
//
// Wraps OpenSSL for SHA-256 hashing and ECDSA signature operations.
// All functions operate on non-owning spans (zero-copy).
//
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"

#include <span>
#include <string>
#include <memory>

namespace blockchain::core::crypto {

// ==============================================================================
// SHA-256 Hashing
// ==============================================================================

/// Single SHA-256 hash of arbitrary data
[[nodiscard]] auto sha256(ByteSpan data) -> Hash256;

/// Double SHA-256 (SHA-256(SHA-256(data))) — used for block hashing and tx hashing
[[nodiscard]] auto doubleSha256(ByteSpan data) -> Hash256;

/// Incremental SHA-256 hasher (for streaming large data without copying)
class Sha256Hasher {
public:
    Sha256Hasher();
    ~Sha256Hasher();

    // Non-copyable, movable
    Sha256Hasher(Sha256Hasher&&) noexcept;
    Sha256Hasher& operator=(Sha256Hasher&&) noexcept;
    Sha256Hasher(const Sha256Hasher&) = delete;
    Sha256Hasher& operator=(const Sha256Hasher&) = delete;

    /// Feed data into the hasher (can be called multiple times)
    void update(ByteSpan data);

    /// Finalize and return the hash. Hasher is consumed (cannot update after this).
    [[nodiscard]] auto finalize() -> Hash256;

    /// Reset the hasher to initial state (for reuse)
    void reset();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// ==============================================================================
// ECDSA Digital Signatures (secp256k1)
// ==============================================================================

/// Verify an ECDSA signature against a message hash and public key
/// @param message_hash  SHA-256 hash of the message (32 bytes)
/// @param signature     DER-encoded signature
/// @param public_key    Compressed or uncompressed public key
/// @return true if the signature is valid
[[nodiscard]] auto verifySignature(const Hash256& message_hash,
                                   ByteSpan signature,
                                   ByteSpan public_key) -> bool;

/// Sign a message hash with a private key
/// @param message_hash  SHA-256 hash of the message (32 bytes)
/// @param private_key   32-byte private key
/// @return DER-encoded signature, or error
[[nodiscard]] auto sign(const Hash256& message_hash,
                        ByteSpan private_key) -> Result<ByteVec>;

/// Generate a new ECDSA key pair
/// @return pair of (private_key [32 bytes], public_key [33 bytes compressed])
[[nodiscard]] auto generateKeyPair() -> Result<std::pair<ByteVec, ByteVec>>;

/// Derive the public key from a private key
/// @param private_key   32-byte private key
/// @return Compressed public key (33 bytes)
[[nodiscard]] auto derivePublicKey(ByteSpan private_key) -> Result<ByteVec>;

// ==============================================================================
// Hash Utilities
// ==============================================================================

/// Convert a Hash256 to a hex string (lowercase, no prefix)
[[nodiscard]] auto hashToHex(const Hash256& hash) -> std::string;

/// Parse a hex string into a Hash256
[[nodiscard]] auto hexToHash(std::string_view hex) -> Result<Hash256>;

/// Check if a hash meets the difficulty target (leading zeros comparison)
[[nodiscard]] auto meetsDifficulty(const Hash256& hash,
                                   DifficultyTarget target) noexcept -> bool;

/// Expand compact difficulty target to a full 256-bit target value
[[nodiscard]] auto expandTarget(DifficultyTarget compact) -> Hash256;

}  // namespace blockchain::core::crypto
