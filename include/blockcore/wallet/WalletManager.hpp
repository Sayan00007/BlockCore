#pragma once

#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Result.hpp"

#include <memory>
#include <mutex>
#include <unordered_map>
#include <vector>

namespace blockchain::wallet {

class WalletManager {
public:
    /// Constructs a WalletManager managing a specific Wallet, linked to a Chain
    WalletManager(std::shared_ptr<Wallet> wallet, core::Chain& chain);

    /// Total available balance across all addresses in the wallet
    [[nodiscard]] auto getBalance() const -> Amount;

    /// Creates and signs a transaction to send `amount` to `to_address` with a given `fee`
    /// This selects UTXOs, creates outputs, and signs inputs.
    [[nodiscard]] auto createTransaction(const core::Address& to_address, 
                                         Amount amount, 
                                         Amount fee) -> Result<std::unique_ptr<core::Transaction>>;

private:
    std::shared_ptr<Wallet> wallet_;
    core::Chain& chain_;

    mutable std::mutex mutex_;

    /// Track unspent outputs owned by this wallet
    std::unordered_map<core::TxOutPoint, core::TxOutput, core::TxOutPointHash> utxos_;

    /// Called when the Chain accepts a new block
    void onBlockAccepted(const core::SharedBlock& block, BlockHeight height);
};

} // namespace blockchain::wallet
