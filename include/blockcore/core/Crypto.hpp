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
// Digital Signatures
// ==============================================================================

enum class SignatureScheme : uint8_t {
    SECP256K1 = 0x00,
    DILITHIUM2 = 0x01
};

/// Verify a signature against a message hash and public key
/// Supports secp256k1 and Dilithium2 (auto-detected via prefix)
/// @param message_hash  SHA-256 hash of the message (32 bytes)
/// @param signature     Signature bytes (prefixed with scheme byte)
/// @param public_key    Public key bytes (prefixed with scheme byte)
/// @return true if the signature is valid
[[nodiscard]] auto verifySignature(const Hash256& message_hash,
                                   ByteSpan signature,
                                   ByteSpan public_key) -> bool;

/// Sign a message hash with a private key
/// @param message_hash  SHA-256 hash of the message (32 bytes)
/// @param private_key   Private key bytes (prefixed with scheme byte)
/// @return Signature bytes (prefixed with scheme byte), or error
[[nodiscard]] auto sign(const Hash256& message_hash,
                        ByteSpan private_key) -> Result<ByteVec>;

/// Generate a new key pair for the specified scheme
/// @param scheme        Signature scheme (SECP256K1 or DILITHIUM2)
/// @return pair of (private_key, public_key) with scheme prefix bytes
[[nodiscard]] auto generateKeyPair(SignatureScheme scheme = SignatureScheme::SECP256K1) -> Result<std::pair<ByteVec, ByteVec>>;

/// Derive the public key from a private key
/// @param private_key   Private key bytes (prefixed with scheme byte)
/// @return Public key bytes (prefixed with scheme byte)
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

// ==============================================================================
// Confidential Transactions & Ring Signatures (Privacy Primitives)
// ==============================================================================

/// Create a Pedersen Commitment (C = r*G + v*H)
/// @param value The amount to hide
/// @param blinding_factor 32-byte scalar (r)
/// @return 33-byte compressed EC point
[[nodiscard]] auto createPedersenCommitment(std::uint64_t value, ByteSpan blinding_factor) -> Result<PedersenCommitment>;

/// Create a simulated Bulletproof range proof (stub for architecture)
[[nodiscard]] auto generateRangeProof(std::uint64_t value, ByteSpan blinding_factor) -> Result<Bulletproof>;

/// Verify a simulated range proof
[[nodiscard]] auto verifyRangeProof(const PedersenCommitment& commitment, const Bulletproof& proof) -> bool;

/// Generate a Key Image (I = x * H(P)) to prevent double-spending
[[nodiscard]] auto generateKeyImage(ByteSpan private_key) -> Result<KeyImage>;

/// Generate a Ring Signature (simulated LSAG for architecture)
/// @param message_hash The hash of the transaction
/// @param private_key The spender's private key
/// @param ring_pubkeys A list of all public keys in the ring (including decoys)
/// @param real_index The index of the true public key in the ring
[[nodiscard]] auto generateRingSignature(const Hash256& message_hash, ByteSpan private_key, std::span<const ByteVec> ring_pubkeys, size_t real_index) -> Result<RingSignature>;

/// Verify a Ring Signature
[[nodiscard]] auto verifyRingSignature(const Hash256& message_hash, const KeyImage& key_image, std::span<const ByteVec> ring_pubkeys, const RingSignature& signature) -> bool;

}  // namespace blockchain::core::crypto
