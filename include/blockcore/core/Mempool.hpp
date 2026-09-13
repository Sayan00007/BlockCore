#pragma once

// ==============================================================================
// BlockCore — Mempool (Transaction Pool)
// ==============================================================================
//
// Thread-safe unconfirmed transaction pool.
// Validates transactions against the current UTXO set before accepting.
//
// Concurrency contract (Phase 2 manifesto):
//   - mempool_mutex_ (plain mutex, lock hierarchy level 1)
//   - Below chain_mutex_ (level 0) — never hold mempool lock while acquiring chain lock
//   - Consensus thread calls removeConfirmed() after block acceptance
//   - Network threads call addTransaction() on incoming txs
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <cstddef>
#include <mutex>
#include <optional>
#include <unordered_map>
#include <vector>

// No forward declaration needed since Types.hpp defines Hash256Hash

namespace blockchain::core {

class Chain;

class Mempool {
public:
    /// Construct a mempool linked to a chain (for UTXO validation)
    explicit Mempool(Chain& chain);
    ~Mempool() = default;

    // Non-copyable, non-movable
    Mempool(const Mempool&) = delete;
    Mempool& operator=(const Mempool&) = delete;
    Mempool(Mempool&&) = delete;
    Mempool& operator=(Mempool&&) = delete;

    // =========================================================================
    // Transaction Management
    // =========================================================================

    /// Add a transaction to the mempool (validates against UTXO set)
    [[nodiscard]] auto addTransaction(Transaction tx) -> VoidResult;

    /// Remove transactions that were included in a confirmed block
    void removeConfirmed(const Block& block);

    /// Get pointers to all pending transactions (snapshot under lock)
    [[nodiscard]] auto getPendingTransactions() const
        -> std::vector<const Transaction*>;

    /// Check if a transaction hash exists in the mempool
    [[nodiscard]] auto contains(const Hash256& tx_hash) const -> bool;

    /// Number of transactions in the pool
    [[nodiscard]] auto size() const -> std::size_t;

    /// Retrieve a transaction by hash (if it exists)
    [[nodiscard]] auto getTransaction(const Hash256& tx_hash) const -> std::optional<Transaction>;

    /// Remove all transactions
    void clear();

    /// Maximum pool size
    static constexpr std::size_t kMaxSize = 5000;

private:
    Chain& chain_;
    mutable std::mutex mempool_mutex_;  // lock hierarchy level 1
    std::unordered_map<Hash256, Transaction, Hash256Hash> transactions_;
};

}  // namespace blockchain::core
