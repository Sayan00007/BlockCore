#pragma once

// ==============================================================================
// BlockCore — Transaction (UTXO Model)
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <vector>
#include <optional>

namespace blockchain::core {

// ==============================================================================
// TxOutPoint — Reference to a specific output of a previous transaction
// ==============================================================================

struct TxOutPoint {
    Hash256     tx_hash{};       ///< Hash of the referenced transaction
    OutputIndex output_index{};  ///< Index of the specific output in that transaction

    auto operator==(const TxOutPoint&) const -> bool = default;
};

/// Hash support for TxOutPoint (used as key in UTXO set unordered_map)
struct TxOutPointHash {
    auto operator()(const TxOutPoint& point) const noexcept -> std::size_t;
};

// ==============================================================================
// TxInput — Consumes a previous transaction output
// ==============================================================================

struct TxInput {
    // Transparent field
    TxOutPoint prev_output{};          ///< The UTXO being spent

    // Privacy fields (RingCT / v3)
    std::vector<TxOutPoint> ring_outputs{}; ///< Decoys + real output
    std::optional<KeyImage> key_image;      ///< Prevents double-spending in RingCT

    ByteVec    signature_script{};     ///< Unlocking script (or Ring Signature)
    std::uint32_t sequence{0xFFFFFFFF}; ///< Sequence number (nLockTime support)
    std::optional<ByteVec> redeemer;    ///< WASM smart contract input arguments

    /// Serialize this input into the provided buffer
    void serialize(ByteVec& buffer, std::uint32_t tx_version = 1) const;

    /// Deserialize a TxInput from a byte span
    /// Returns the parsed input and the number of bytes consumed
    [[nodiscard]] static auto deserialize(ByteSpan data, std::uint32_t tx_version = 1) -> Result<std::pair<TxInput, std::size_t>>;

    /// Estimated size in bytes (for block size limit checks)
    [[nodiscard]] auto estimatedSize(std::uint32_t tx_version = 1) const noexcept -> std::size_t;
};

// ==============================================================================
// TxOutput — Creates a new spendable output
// ==============================================================================

struct TxOutput {
    // Transparent field
    Amount  value{0};              ///< Value in smallest units (no floating point)

    // Privacy fields (CT/RingCT / v3)
    std::optional<PedersenCommitment> commitment;
    std::optional<Bulletproof> range_proof;

    ByteVec pubkey_script{};       ///< Locking script (hash of recipient's public key)
    std::optional<ByteVec> datum;  ///< WASM smart contract state

    /// Serialize this output into the provided buffer
    void serialize(ByteVec& buffer, std::uint32_t tx_version = 1) const;

    /// Deserialize a TxOutput from a byte span
    [[nodiscard]] static auto deserialize(ByteSpan data, std::uint32_t tx_version = 1) -> Result<std::pair<TxOutput, std::size_t>>;

    /// Estimated size in bytes
    [[nodiscard]] auto estimatedSize(std::uint32_t tx_version = 1) const noexcept -> std::size_t;
};

// ==============================================================================
// UTXO Entry — An unspent transaction output in the active set
// ==============================================================================

struct UtxoEntry {
    TxOutput    output;          ///< The output data (value + script)
    BlockHeight block_height;    ///< Height of the block containing this UTXO
    bool        is_coinbase;     ///< Whether this came from a coinbase transaction
};

// ==============================================================================
// Transaction — The atomic unit of value transfer
// ==============================================================================
//
// Ownership semantics:
//   - Move-only BEFORE mempool/chain insertion
//   - After insertion, accessed via shared_ptr<const Transaction>
//
// UTXO model:
//   - Each input references a previous output (TxOutPoint)
//   - Each output creates a new spendable UTXO
//   - Sum(inputs) >= Sum(outputs); difference is the miner fee
//
// ==============================================================================

class Transaction {
public:
    // --- Construction ---

    Transaction() = default;

    /// Construct with inputs and outputs (moved in)
    Transaction(std::vector<TxInput> inputs,
                std::vector<TxOutput> outputs,
                std::uint32_t version = 1,
                Timestamp lock_time = 0);

    // --- Move-only semantics (before chain insertion) ---
    Transaction(Transaction&&) noexcept = default;
    Transaction& operator=(Transaction&&) noexcept = default;
    Transaction(const Transaction&) = delete;
    Transaction& operator=(const Transaction&) = delete;



    // --- Accessors ---

    [[nodiscard]] auto version() const noexcept -> std::uint32_t { return version_; }
    [[nodiscard]] auto lockTime() const noexcept -> Timestamp { return lock_time_; }
    [[nodiscard]] auto inputs() const noexcept -> std::span<const TxInput> { return inputs_; }
    [[nodiscard]] auto outputs() const noexcept -> std::span<const TxOutput> { return outputs_; }

    /// Lazily computed and cached transaction hash (double SHA-256)
    [[nodiscard]] auto hash() const -> const Hash256&;

    /// Is this a coinbase transaction? (single input with null prev_output)
    [[nodiscard]] auto isCoinbase() const noexcept -> bool;

    /// Total output value
    [[nodiscard]] auto totalOutputValue() const noexcept -> Amount;

    /// Estimated serialized size in bytes
    [[nodiscard]] auto estimatedSize() const noexcept -> std::size_t;

    // --- Serialization ---

    void serialize(ByteVec& buffer) const;

    [[nodiscard]] static auto deserialize(ByteSpan data) -> Result<std::pair<Transaction, std::size_t>>;

    // --- Validation ---

    /// Basic structural validation (non-empty inputs/outputs, sane sizes, positive values)
    /// Does NOT validate signatures or UTXO availability — that requires chain context.
    [[nodiscard]] auto validateStructure() const -> VoidResult;

    // --- Deep copy (explicit, for when shared_ptr promotion requires it) ---

    [[nodiscard]] auto clone() const -> Transaction;

private:
    std::uint32_t            version_{1};
    Timestamp                lock_time_{0};
    std::vector<TxInput>     inputs_{};
    std::vector<TxOutput>    outputs_{};

    /// Cached hash (computed lazily on first call to hash())
    mutable Hash256          cached_hash_{};
    mutable bool             hash_computed_{false};

    /// Invalidate cached hash (called when tx is modified)
    void invalidateHash() noexcept;
};

// ==============================================================================
// Coinbase Transaction Factory
// ==============================================================================

/// Create a coinbase transaction for the given block height and reward
[[nodiscard]] auto createCoinbaseTx(BlockHeight height,
                                    Amount reward,
                                    const ByteVec& miner_pubkey_script) -> Transaction;

}  // namespace blockchain::core
