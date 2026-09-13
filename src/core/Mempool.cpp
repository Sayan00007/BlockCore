// ==============================================================================
// BlockCore — Mempool Implementation
// ==============================================================================

#include "blockcore/core/Mempool.hpp"
#include "blockcore/core/Chain.hpp"

namespace blockchain::core {

Mempool::Mempool(Chain& chain)
    : chain_(chain)
{}

auto Mempool::addTransaction(Transaction tx) -> VoidResult {
    auto tx_hash = tx.hash();

    // Validate against current UTXO set (this acquires chain_mutex_ internally,
    // which is level 0 — safe since we haven't acquired mempool_mutex_ yet)
    if (auto res = chain_.validateTransaction(tx); !res) {
        return res;
    }

    std::scoped_lock lock(mempool_mutex_);

    // Reject duplicates
    if (transactions_.contains(tx_hash)) {
        return makeError(ErrorCode::kAlreadyExists, "Transaction already in mempool");
    }

    // Reject if full
    if (transactions_.size() >= kMaxSize) {
        return makeError(ErrorCode::kInvalidArgument, "Mempool is full");
    }

    transactions_.emplace(tx_hash, std::move(tx));
    return {};
}

void Mempool::removeConfirmed(const Block& block) {
    std::scoped_lock lock(mempool_mutex_);

    for (const auto& tx : block.transactions()) {
        transactions_.erase(tx.hash());
    }
}

auto Mempool::getPendingTransactions() const
    -> std::vector<const Transaction*> {
    std::scoped_lock lock(mempool_mutex_);

    std::vector<const Transaction*> result;
    result.reserve(transactions_.size());
    for (const auto& [hash, tx] : transactions_) {
        result.push_back(&tx);
    }
    return result;
}

auto Mempool::contains(const Hash256& tx_hash) const -> bool {
    std::scoped_lock lock(mempool_mutex_);
    return transactions_.contains(tx_hash);
}

auto Mempool::size() const -> std::size_t {
    std::scoped_lock lock(mempool_mutex_);
    return transactions_.size();
}

auto Mempool::getTransaction(const Hash256& tx_hash) const -> std::optional<Transaction> {
    std::scoped_lock lock(mempool_mutex_);
    auto it = transactions_.find(tx_hash);
    if (it != transactions_.end()) {
        return it->second.clone(); // deep copy since Transaction is move-only
    }
    return std::nullopt;
}

void Mempool::clear() {
    std::scoped_lock lock(mempool_mutex_);
    transactions_.clear();
}

}  // namespace blockchain::core
