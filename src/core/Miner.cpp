// ==============================================================================
// BlockCore — Miner Implementation
// ==============================================================================

#include "blockcore/core/Miner.hpp"
#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/util/Logger.hpp"

#include <chrono>
#include <vector>

namespace blockchain::core {

Miner::Miner(Chain& chain, Mempool& mempool)
    : chain_(chain), mempool_(mempool) {}

Miner::~Miner() {
    stop();
}

void Miner::start(const PublicKey& miner_key, const std::string& mining_message) {
    bool expected = false;
    if (is_mining_.compare_exchange_strong(expected, true)) {
        LOG_INFO("Starting miner...");
        mining_thread_ = std::jthread([this, miner_key, mining_message](std::stop_token stoken) {
            miningLoop(std::move(stoken), miner_key, mining_message);
        });
    }
}

void Miner::stop() {
    bool expected = true;
    if (is_mining_.compare_exchange_strong(expected, false)) {
        LOG_INFO("Stopping miner...");
        if (mining_thread_.joinable()) {
            mining_thread_.request_stop();
            mining_thread_.join();
        }
    }
}

auto Miner::isMining() const noexcept -> bool {
    return is_mining_.load(std::memory_order_relaxed);
}

void Miner::miningLoop(std::stop_token stoken, PublicKey miner_key, std::string mining_message) {
    // Basic pubkey script for the miner (just an OP_RETURN or simple push for now)
    // In a real implementation this would be a P2PKH script.
    ByteVec pubkey_script(miner_key.begin(), miner_key.end());
    
    // Add the message to the pubkey script just so it's somewhere in the coinbase
    if (!mining_message.empty()) {
        pubkey_script.push_back(Byte{0x6a}); // OP_RETURN
        for (char c : mining_message) {
            pubkey_script.push_back(static_cast<Byte>(c));
        }
    }

    while (!stoken.stop_requested()) {
        // 1. Get chain state
        auto current_height = chain_.height();
        auto target_height = current_height + 1;
        auto prev_hash_opt = chain_.getHashByHeight(current_height);
        if (!prev_hash_opt) {
            std::this_thread::sleep_for(std::chrono::milliseconds(100));
            continue;
        }
        Hash256 prev_hash = *prev_hash_opt;
        DifficultyTarget target = chain_.currentDifficulty();
        Amount reward = Chain::blockReward(target_height);

        // 2. Gather transactions
        auto pending_txs_ptrs = mempool_.getPendingTransactions();
        std::vector<Transaction> block_txs;
        
        // Add Coinbase first
        block_txs.push_back(createCoinbaseTx(target_height, reward, pubkey_script));
        
        // Add mempool txs (simplistic: no fee ordering, just grab them)
        std::size_t current_size = block_txs[0].estimatedSize();
        for (const auto* tx_ptr : pending_txs_ptrs) {
            if (current_size + tx_ptr->estimatedSize() > kMaxBlockSize) {
                break;
            }
            block_txs.push_back(tx_ptr->clone());
            current_size += tx_ptr->estimatedSize();
        }

        // 3. Compute Merkle Root
        Hash256 merkle_root = computeMerkleRoot(block_txs);

        // 4. Assemble Block Header
        BlockHeader header{};
        header.version = 1;
        header.prev_hash = prev_hash;
        header.merkle_root = merkle_root;
        header.timestamp = static_cast<Timestamp>(std::time(nullptr));
        header.difficulty_target = target;
        header.nonce = 0;

        // 5. Proof of Work Loop
        bool solved = false;
        std::uint64_t hashes = 0;
        auto last_time_update = std::chrono::steady_clock::now();

        while (!stoken.stop_requested()) {
            // Check if chain advanced
            if (chain_.height() > current_height) {
                // Someone else found a block, restart!
                break;
            }

            // Update timestamp every second
            auto now = std::chrono::steady_clock::now();
            if (now - last_time_update > std::chrono::seconds(1)) {
                header.timestamp = static_cast<Timestamp>(std::time(nullptr));
                last_time_update = now;
            }

            // Hash
            header.hash_computed = false;
            Hash256 current_hash = header.computeHash();
            
            // Check target (simplistic array comparison assuming big-endian logic in difficulty)
            // Since we use 256-bit hashes, we can use compareTarget() if we had one.
            if (crypto::meetsDifficulty(current_hash, target)) {
                solved = true;
                break;
            }

            header.nonce++;
            hashes++;
            
            // Yield occasionally
            if (hashes % 10000 == 0) {
                std::this_thread::yield();
            }
        }

        if (solved && !stoken.stop_requested()) {
            // We found a block!
            LOG_INFO("Miner found block at height " + std::to_string(target_height) + 
                     " with " + std::to_string(block_txs.size()) + " txs. Hashes: " + std::to_string(hashes));
            
            auto block = std::make_unique<Block>(header, std::move(block_txs));
            auto res = chain_.addBlock(std::move(block));
            if (!res) {
                LOG_WARN("Miner submitted invalid block: " + std::string(res.error().message()));
            } else {
                LOG_INFO("Mined block accepted by chain!");
            }
        }
    }
}

}  // namespace blockchain::core
