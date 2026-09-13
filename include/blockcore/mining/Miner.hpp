#pragma once

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Address.hpp"
#include "blockcore/core/Mempool.hpp"

#include <memory>
#include <optional>

namespace blockchain::mining {

class Miner {
public:
    Miner(core::Chain& chain, core::Mempool& mempool);

    /// Generates a new block, appending it to the tip of the chain.
    /// The block includes a coinbase transaction paying `reward_address`.
    /// Performs Proof-of-Work locally until a valid block hash is found.
    /// Returns the generated block if successful.
    [[nodiscard]] auto generateBlock(const core::Address& reward_address) -> std::optional<core::SharedBlock>;

    /// The block reward amount (e.g. 50 BXC = 50 * 10^8 units)
    static constexpr Amount BLOCK_REWARD = 50'000'000'00; 

    /// Creates a coinbase transaction paying the given address
    [[nodiscard]] static auto createCoinbaseTx(const core::Address& address, uint32_t height) -> std::unique_ptr<core::Transaction>;

private:
    core::Chain& chain_;
    core::Mempool& mempool_;
};

} // namespace blockchain::mining
