#include "blockcore/mining/Miner.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/core/Types.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Block.hpp"

#include <chrono>
#include <iostream>
#include <iomanip>
#include <vector>
#include <format>

namespace blockchain::mining {

Miner::Miner(core::Chain& chain, core::Mempool& mempool)
    : chain_(chain), mempool_(mempool) {}

auto Miner::createCoinbaseTx(const core::Address& address, uint32_t height) -> std::unique_ptr<core::Transaction> {
    // Coinbase input (prev_output is all zeros, index is FFFFFFFF)
    core::TxInput input;
    input.prev_output.tx_hash.fill(std::byte{0});
    input.prev_output.output_index = 0xFFFFFFFF;
    
    // The signature script contains the height (BIP34) and some arbitrary extra nonce
    input.signature_script.push_back(static_cast<std::byte>(height & 0xFF));
    input.signature_script.push_back(static_cast<std::byte>((height >> 8) & 0xFF));
    input.signature_script.push_back(static_cast<std::byte>((height >> 16) & 0xFF));
    input.signature_script.push_back(static_cast<std::byte>((height >> 24) & 0xFF));
    
    input.sequence = 0xFFFFFFFF;

    // Coinbase output (pays the miner)
    core::TxOutput output;
    output.value = BLOCK_REWARD;
    
    // P2PKH locking script
    output.pubkey_script.push_back(std::byte{0x76}); // OP_DUP
    output.pubkey_script.push_back(std::byte{0xA9}); // OP_HASH160
    output.pubkey_script.push_back(std::byte{0x14}); // Push 20 bytes
    const auto& pkh = address.getHash();
    output.pubkey_script.insert(output.pubkey_script.end(), pkh.begin(), pkh.end());
    output.pubkey_script.push_back(std::byte{0x88}); // OP_EQUALVERIFY
    output.pubkey_script.push_back(std::byte{0xAC}); // OP_CHECKSIG
    
    std::vector<core::TxInput> inputs;
    inputs.push_back(input);
    
    std::vector<core::TxOutput> outputs;
    outputs.push_back(output);

    return std::make_unique<core::Transaction>(std::move(inputs), std::move(outputs));
}

auto Miner::generateBlock(const core::Address& reward_address) -> std::optional<core::SharedBlock> {
    // 1. Get current chain tip
    auto best_block = chain_.tip();
    uint32_t height = static_cast<uint32_t>(chain_.height() + 1);
    
    // 2. Create new block header
    core::BlockHeader header;
    header.version = 1;
    header.prev_hash = (best_block) ? best_block->hash() : kNullHash;
    header.timestamp = static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::seconds>(
        std::chrono::system_clock::now().time_since_epoch()).count());
    
    // We get the target difficulty from the chain
    header.difficulty_target = chain_.currentDifficulty();

    // 3. Add Coinbase transaction
    std::vector<core::Transaction> txs;
    auto coinbase = createCoinbaseTx(reward_address, height);
    txs.push_back(std::move(*coinbase));

    // 4. Add mempool transactions
    auto pending_txs = mempool_.getPendingTransactions();
    for (const auto* tx : pending_txs) {
        txs.push_back(tx->clone());
    }

    // 5. Calculate Merkle Root
    header.merkle_root = core::computeMerkleRoot(std::span<const core::Transaction>{txs});

    // 6. Proof of Work loop (mine the block)
    header.nonce = 0;
    
    LOG_INFO(std::format("Miner: Starting PoW for block {}...", height));
    
    auto start_time = std::chrono::steady_clock::now();
    bool found = false;
    
    while (header.nonce < 0xFFFFFFFF) {
        auto hash = header.computeHash();
        
        if (core::crypto::meetsDifficulty(hash, header.difficulty_target)) {
            found = true;
            LOG_INFO(std::format("Miner: Found block! Hash starts with {:02x}{:02x}{:02x}{:02x}...", 
                    static_cast<int>(hash[0]), static_cast<int>(hash[1]), 
                    static_cast<int>(hash[2]), static_cast<int>(hash[3])));
            break;
        }
        
        header.nonce++;
        header.hash_computed = false;
    }
    
    auto end_time = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(end_time - start_time).count();
    
    if (found) {
        LOG_INFO(std::format("Miner: Mined block in {} ms with nonce {}", ms, header.nonce));
        
        // Create full block
        auto block = std::make_unique<core::Block>(header, std::move(txs));
        
        auto add_res = chain_.addBlock(std::move(block));
        if (add_res) {
            LOG_INFO(std::format("Miner: Block {} successfully added to chain", height));
            // Return tip which is our newly added block
            return chain_.tip();
        } else {
            LOG_ERROR(std::format("Miner: Mined block was rejected by chain! Error: {}", add_res.error().message()));
            return std::nullopt;
        }
    } else {
        LOG_ERROR("Miner: Failed to find block (nonce overflow)");
        return std::nullopt;
    }
}

} // namespace blockchain::mining
