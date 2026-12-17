#pragma once

#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Result.hpp"

#include <memory>
#include <mutex>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace blockchain::wallet {

class WalletManager {
public:
    /// Constructs a WalletManager managing a specific Wallet, linked to a Chain
    WalletManager(std::shared_ptr<Wallet> wallet, core::Chain& chain);

    /// Total available balance across all addresses in the wallet
    [[nodiscard]] auto getBalance() const -> Amount;

    [[nodiscard]] auto createTransaction(const core::Address& to_address, 
                                         Amount amount, 
                                         Amount fee) -> Result<std::unique_ptr<core::Transaction>>;

    [[nodiscard]] auto createRingCtTransaction(const core::Address& to_address, 
                                               Amount amount, 
                                               Amount fee,
                                               size_t ring_size = 11) -> Result<std::unique_ptr<core::Transaction>>;

    /// Restore UTXOs from an unconfirmed transaction if broadcast/mempool fails
    void revertPendingSpend(std::span<const core::TxOutPoint> outpoints);

    [[nodiscard]] auto getWallet() const -> std::shared_ptr<Wallet> { return wallet_; }

private:
    std::shared_ptr<Wallet> wallet_;
    core::Chain& chain_;

    mutable std::mutex mutex_;

    /// Track unspent outputs owned by this wallet (synchronized with chain_)
    mutable std::unordered_map<core::TxOutPoint, core::TxOutput, core::TxOutPointHash> utxos_;

    /// Track UTXOs spent in unconfirmed local transactions until confirmed on chain
    mutable std::unordered_set<core::TxOutPoint, core::TxOutPointHash> pending_spent_utxos_;

    /// Refresh utxos_ from chain_ without violating Chain->WalletManager lock ordering
    void syncFromChain() const;

    /// Called when the Chain accepts a new block
    void onBlockAccepted(const core::SharedBlock& block, BlockHeight height);
};

} // namespace blockchain::wallet
