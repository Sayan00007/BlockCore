#pragma once

// ==============================================================================
// BlockCore — Block & BlockHeader
// ==============================================================================
//
// Memory layout follows the hot/cold split from the Phase 2 manifesto:
//   - BlockHeader (~120 bytes, hot path) — fits in 2 cache lines
//   - Block body (variable size, cold path) — only touched during validation
//
// Ownership semantics:
//   - unique_ptr<Block> during mining and validation
//   - Promoted to shared_ptr<const Block> upon chain insertion
//   - Never copied; only moved or shared via shared_ptr
//
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <memory>
#include <span>
#include <vector>

namespace blockchain::core {

// ==============================================================================
// BlockHeader — Hot path structure (~120 bytes)
// ==============================================================================

struct BlockHeader {
    BlockVersion     version{1};           ///< Block format version
    Hash256          prev_hash{};          ///< Hash of the previous block header
    Hash256          merkle_root{};        ///< Merkle root of all transactions
    Timestamp        timestamp{0};         ///< Block creation time (unix seconds)
    DifficultyTarget difficulty_target{0}; ///< Compact difficulty representation
    Nonce            nonce{0};             ///< Proof-of-Work nonce

    // --- Cached block hash (computed from header fields only) ---
    mutable Hash256  block_hash{};         ///< Cached double-SHA256 of the header
    mutable bool     hash_computed{false}; ///< Whether block_hash is valid

    /// Compute and cache the block hash (double SHA-256 of serialized header)
    [[nodiscard]] auto computeHash() const -> const Hash256&;

    /// Serialize only the header fields (for hashing — excludes cached hash)
    void serialize(ByteVec& buffer) const;

    /// Deserialize a header from a byte span
    [[nodiscard]] static auto deserialize(ByteSpan data)
        -> Result<std::pair<BlockHeader, std::size_t>>;

    /// Size of the serialized header in bytes (constant)
    static constexpr std::size_t kSerializedSize =
        sizeof(BlockVersion) +      // version:           4 bytes
        kHashSize +                  // prev_hash:        32 bytes
        kHashSize +                  // merkle_root:      32 bytes
        sizeof(Timestamp) +          // timestamp:         8 bytes
        sizeof(DifficultyTarget) +   // difficulty_target: 4 bytes
        sizeof(Nonce);               // nonce:             8 bytes
                                     // Total:            88 bytes

    auto operator==(const BlockHeader& other) const -> bool = default;
};

// ==============================================================================
// Block — Complete block (header + transactions)
// ==============================================================================

class Block {
public:
    // --- Construction ---

    Block() = default;

    /// Construct a block with a header and a list of transactions
    Block(BlockHeader header, std::vector<Transaction> transactions);

    // --- Move-only semantics ---
    Block(Block&&) noexcept = default;
    Block& operator=(Block&&) noexcept = default;
    Block(const Block&) = delete;
    Block& operator=(const Block&) = delete;

    // --- Header accessors (hot path) ---

    [[nodiscard]] auto header() const noexcept -> const BlockHeader& {
        return header_;
    }

    [[nodiscard]] auto version() const noexcept -> BlockVersion {
        return header_.version;
    }

    [[nodiscard]] auto prevHash() const noexcept -> const Hash256& {
        return header_.prev_hash;
    }

    [[nodiscard]] auto merkleRoot() const noexcept -> const Hash256& {
        return header_.merkle_root;
    }

    [[nodiscard]] auto timestamp() const noexcept -> Timestamp {
        return header_.timestamp;
    }

    [[nodiscard]] auto difficultyTarget() const noexcept -> DifficultyTarget {
        return header_.difficulty_target;
    }

    [[nodiscard]] auto nonce() const noexcept -> Nonce {
        return header_.nonce;
    }

    /// Compute (or return cached) block hash
    [[nodiscard]] auto hash() const -> const Hash256& {
        return header_.computeHash();
    }

    // --- Body accessors (cold path) ---

    [[nodiscard]] auto transactions() const noexcept
        -> std::span<const Transaction> {
        return transactions_;
    }

    [[nodiscard]] auto transactionCount() const noexcept -> std::size_t {
        return transactions_.size();
    }

    // --- Mutators (only valid before chain insertion) ---

    /// Set the nonce (used during PoW mining)
    void setNonce(Nonce n) noexcept {
        header_.nonce = n;
        header_.hash_computed = false;  // Invalidate cached hash
    }

    /// Set the timestamp
    void setTimestamp(Timestamp t) noexcept {
        header_.timestamp = t;
        header_.hash_computed = false;
    }

    /// Access the mutable header (for mining)
    [[nodiscard]] auto mutableHeader() noexcept -> BlockHeader& {
        return header_;
    }

    // --- Serialization ---

    /// Serialize the entire block (header + all transactions)
    void serialize(ByteVec& buffer) const;

    /// Deserialize a complete block from a byte span
    [[nodiscard]] static auto deserialize(ByteSpan data) -> Result<Block>;

    // --- Validation ---

    /// Structural validation: header fields, transaction list, Merkle root consistency
    /// Does NOT validate PoW or contextual rules (those require chain state).
    [[nodiscard]] auto validateStructure() const -> VoidResult;

    /// Compute the Merkle root from the transaction list
    [[nodiscard]] auto computeMerkleRoot() const -> Hash256;

    /// Estimated serialized size in bytes
    [[nodiscard]] auto estimatedSize() const noexcept -> std::size_t;

    // --- Deep copy (explicit, for shared_ptr promotion) ---

    [[nodiscard]] auto clone() const -> Block;

private:
    BlockHeader              header_{};
    std::vector<Transaction> transactions_{};
};

// ==============================================================================
// Genesis Block Factory
// ==============================================================================

/// Create the genesis block (hardcoded, deterministic)
[[nodiscard]] auto createGenesisBlock() -> Block;

// ==============================================================================
// Convenience: Block stored in the chain as shared_ptr<const Block>
// ==============================================================================

using SharedBlock    = std::shared_ptr<const Block>;
using SharedBlockVec = std::vector<SharedBlock>;

}  // namespace blockchain::core
