#pragma once

// ==============================================================================
// BlockCore — Chain (Thread-Safe Ledger Manager)
// ==============================================================================
//
// Concurrency contract (from Phase 2 manifesto):
//   - chain_mutex_ (shared_mutex, lock hierarchy level 0)
//   - Single writer: consensus thread only
//   - Multiple concurrent readers: network, mining, RPC threads
//   - UTXO set protected under the same chain_mutex_
//
// Responsibilities:
//   - Genesis block initialization
//   - Block validation and insertion (PoW, difficulty, structure)
//   - Dynamic difficulty retargeting (epoch-based)
//   - Orphan block buffering and resolution
//   - Longest-chain fork resolution
//   - UTXO set management
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <atomic>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <shared_mutex>
#include <unordered_map>
#include <vector>

namespace blockchain::core {

// Forward declarations
class IStorageEngine;  // Defined in storage module

// ==============================================================================
// UTXO Entry — An unspent transaction output in the active set
// ==============================================================================

struct UtxoEntry {
    TxOutput    output;          ///< The output data (value + script)
    BlockHeight block_height;    ///< Height of the block containing this UTXO
    bool        is_coinbase;     ///< Whether this came from a coinbase transaction
};

// ==============================================================================
// Chain Event Callbacks
// ==============================================================================

/// Called when a new block is accepted into the chain
using BlockAcceptedCallback = std::function<void(const SharedBlock& block, BlockHeight height)>;

/// Called when a fork switch occurs (old tip → new tip)
using ForkSwitchCallback = std::function<void(const SharedBlock& old_tip,
                                               const SharedBlock& new_tip,
                                               BlockHeight fork_height)>;

// ==============================================================================
// Chain — The Ledger State Machine
// ==============================================================================

class Chain {
public:
    // --- Construction ---

    Chain();
    ~Chain();

    // Non-copyable, non-movable (singleton-like per node)
    Chain(const Chain&) = delete;
    Chain& operator=(const Chain&) = delete;
    Chain(Chain&&) = delete;
    Chain& operator=(Chain&&) = delete;

    // --- Initialization ---

    /// Initialize the chain: load from storage or create genesis block
    [[nodiscard]] auto initialize(std::shared_ptr<IStorageEngine> storage = nullptr)
        -> VoidResult;

    // =========================================================================
    // READ Operations (shared_lock — concurrent access OK)
    // =========================================================================

    /// Current chain height (0 = genesis only)
    /// Uses atomic for lock-free fast path
    [[nodiscard]] auto height() const noexcept -> BlockHeight;

    /// Get the tip (latest) block
    [[nodiscard]] auto tip() const -> SharedBlock;

    /// Get a block by its hash
    [[nodiscard]] auto getBlockByHash(const Hash256& hash) const -> std::optional<SharedBlock>;

    /// Get a block by height
    [[nodiscard]] auto getBlockByHeight(BlockHeight height) const -> std::optional<SharedBlock>;

    /// Get the block header at a given height (hot path — no tx data loaded)
    [[nodiscard]] auto getHeaderByHeight(BlockHeight height) const
        -> std::optional<BlockHeader>;

    /// Get the hash of the block at a given height
    [[nodiscard]] auto getHashByHeight(BlockHeight height) const -> std::optional<Hash256>;

    /// Check if a block hash exists in the chain
    [[nodiscard]] auto containsBlock(const Hash256& hash) const noexcept -> bool;

    /// Look up a UTXO by outpoint
    [[nodiscard]] auto getUtxo(const TxOutPoint& outpoint) const -> std::optional<UtxoEntry>;

    /// Check if a UTXO exists
    [[nodiscard]] auto hasUtxo(const TxOutPoint& outpoint) const noexcept -> bool;

    /// Get the current difficulty target for the next block
    [[nodiscard]] auto currentDifficulty() const -> DifficultyTarget;

    /// Calculate the block reward at a given height (with halving)
    [[nodiscard]] static auto blockReward(BlockHeight height) noexcept -> Amount;

    // =========================================================================
    // WRITE Operations (unique_lock — consensus thread ONLY)
    // =========================================================================

    /// Validate and add a block to the chain
    /// Performs: structural validation, PoW check, prev_hash linkage,
    ///           difficulty verification, Merkle root verification,
    ///           transaction validation, UTXO updates
    [[nodiscard]] auto addBlock(std::unique_ptr<Block> block) -> VoidResult;

    // =========================================================================
    // Consensus Queries
    // =========================================================================

    /// Calculate the expected difficulty for the next block (retargeting)
    [[nodiscard]] auto calculateNextDifficulty() const -> DifficultyTarget;

    /// Validate a block against the current chain state (without inserting)
    [[nodiscard]] auto validateBlock(const Block& block) const -> VoidResult;

    /// Validate a transaction against the current UTXO set
    [[nodiscard]] auto validateTransaction(const Transaction& tx) const -> VoidResult;

    // =========================================================================
    // Event Subscriptions
    // =========================================================================

    void onBlockAccepted(BlockAcceptedCallback callback);
    void onForkSwitch(ForkSwitchCallback callback);

private:
    // --- Chain state (protected by chain_mutex_, lock level 0) ---
    mutable std::shared_mutex chain_mutex_;

    /// Ordered list of blocks by height (index = height)
    std::vector<SharedBlock> blocks_;

    /// Hash → Block lookup (O(1) retrieval by hash)
    std::unordered_map<Hash256, SharedBlock, TxOutPointHash> block_index_;
    // Note: reusing TxOutPointHash is temporary; will define Hash256Hash

    /// Active UTXO set
    std::unordered_map<TxOutPoint, UtxoEntry, TxOutPointHash> utxo_set_;

    /// Orphan blocks waiting for their parent
    std::unordered_map<Hash256, std::unique_ptr<Block>, TxOutPointHash> orphan_blocks_;

    // --- Atomic fast-path reads (no lock needed) ---
    alignas(64) std::atomic<BlockHeight> chain_height_{0};

    // --- Storage backend (optional) ---
    std::shared_ptr<IStorageEngine> storage_;

    // --- Event callbacks ---
    std::vector<BlockAcceptedCallback> on_block_accepted_;
    std::vector<ForkSwitchCallback>    on_fork_switch_;

    // --- Internal helpers (must be called under appropriate lock) ---

    /// Validate PoW: hash meets difficulty target
    [[nodiscard]] auto validatePoW(const Block& block) const -> VoidResult;

    /// Apply a block's transactions to the UTXO set
    [[nodiscard]] auto applyBlockToUtxo(const Block& block, BlockHeight height) -> VoidResult;

    /// Revert a block's transactions from the UTXO set (for fork rollback)
    [[nodiscard]] auto revertBlockFromUtxo(const Block& block) -> VoidResult;

    /// Attempt to resolve orphan blocks after a new block is accepted
    void resolveOrphans(const Hash256& parent_hash);

    /// Compute retarget difficulty based on the last epoch's timestamps
    [[nodiscard]] auto computeRetargetDifficulty(BlockHeight height) const -> DifficultyTarget;
};

}  // namespace blockchain::core

// ==============================================================================
// Hash256 hash function (for use in unordered containers)
// ==============================================================================

namespace blockchain {

struct Hash256Hash {
    auto operator()(const Hash256& hash) const noexcept -> std::size_t {
        // Use first 8 bytes of the 32-byte hash as the bucket hash
        // SHA-256 output has excellent distribution; no further mixing needed
        std::size_t result = 0;
        std::memcpy(&result, hash.data(), sizeof(result));
        return result;
    }
};

}  // namespace blockchain
