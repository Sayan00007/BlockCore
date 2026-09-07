#pragma once

// ==============================================================================
// BlockCore — Miner
// ==============================================================================
//
// Background worker that continuously generates blocks and performs
// Proof of Work to extend the chain.
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Types.hpp"

#include <atomic>
#include <memory>
#include <thread>
#include <string>

namespace blockchain::core {

class Miner {
public:
    /// Construct a Miner linked to a Chain and Mempool
    Miner(Chain& chain, Mempool& mempool);
    ~Miner();

    // Non-copyable, non-movable
    Miner(const Miner&) = delete;
    Miner& operator=(const Miner&) = delete;
    Miner(Miner&&) = delete;
    Miner& operator=(Miner&&) = delete;

    /// Start the mining thread
    /// @param miner_key The public key to pay the block reward to
    /// @param mining_message Optional message to include in the coinbase
    void start(const PublicKey& miner_key, const std::string& mining_message = "Mined by BlockCore");

    /// Stop the mining thread
    void stop();

    /// Check if currently mining
    [[nodiscard]] auto isMining() const noexcept -> bool;

private:
    void miningLoop(std::stop_token stoken, PublicKey miner_key, std::string mining_message);

    Chain& chain_;
    Mempool& mempool_;

    std::jthread mining_thread_;
    std::atomic<bool> is_mining_{false};
};

}  // namespace blockchain::core
