// ==============================================================================
// BlockCore — Chain Implementation
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Address.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Script.hpp"
#include "blockcore/storage/IStorageEngine.hpp"
#include "blockcore/util/Logger.hpp"
#include "blockcore/vm/WasmHost.hpp"

#include <chrono>

namespace blockchain::core {

Chain::Chain() = default;
Chain::~Chain() = default;

auto Chain::initialize(std::shared_ptr<IStorageEngine> storage) -> VoidResult {
    std::unique_lock lock(chain_mutex_);
    storage_ = std::move(storage);
    
    // Create Genesis Block
    auto genesis = createGenesisBlock();
    auto hash = genesis.hash();
    auto shared_genesis = std::make_shared<const Block>(std::move(genesis));

    // Apply Genesis
    blocks_.push_back(shared_genesis);
    block_index_[hash] = shared_genesis;
    
    // Initialize BlockTree
    block_tree_.init(shared_genesis);
    
    auto undo_res = applyBlockToUtxo(*shared_genesis, 0);
    if (!undo_res.has_value()) return std::unexpected(undo_res.error());
    
    undo_blocks_.push_back(std::move(undo_res.value()));
    chain_height_.store(0);
    return {};
}

auto Chain::height() const noexcept -> BlockHeight { return chain_height_.load(); }

auto Chain::tip() const -> SharedBlock {
    std::shared_lock lock(chain_mutex_);
    return blocks_.empty() ? nullptr : blocks_.back();
}

auto Chain::getBlockByHash(const Hash256& hash) const -> std::optional<SharedBlock> {
    std::shared_lock lock(chain_mutex_);
    if (auto it = block_index_.find(hash); it != block_index_.end()) {
        return it->second;
    }
    return std::nullopt;
}

auto Chain::getBlockByHeight(BlockHeight height) const -> std::optional<SharedBlock> {
    std::shared_lock lock(chain_mutex_);
    if (height < blocks_.size()) {
        return blocks_[height];
    }
    return std::nullopt;
}

auto Chain::getHeaderByHeight(BlockHeight height) const -> std::optional<BlockHeader> {
    if (auto block = getBlockByHeight(height)) {
        return (*block)->header();
    }
    return std::nullopt;
}

auto Chain::getHashByHeight(BlockHeight height) const -> std::optional<Hash256> {
    if (auto block = getBlockByHeight(height)) {
        return (*block)->hash();
    }
    return std::nullopt;
}

auto Chain::containsBlock(const Hash256& hash) const noexcept -> bool {
    std::shared_lock lock(chain_mutex_);
    return block_index_.contains(hash);
}

auto Chain::getUtxo(const TxOutPoint& outpoint) const -> std::optional<UtxoEntry> {
    std::shared_lock lock(chain_mutex_);
    if (auto it = utxo_set_.find(outpoint); it != utxo_set_.end()) {
        return it->second;
    }
    return std::nullopt;
}

auto Chain::getUtxosByAddress(const Address& address) const -> std::vector<std::pair<TxOutPoint, UtxoEntry>> {
    std::vector<std::pair<TxOutPoint, UtxoEntry>> result;
    const auto& hash = address.getHash();
    
    std::shared_lock lock(chain_mutex_);
    for (const auto& [outpoint, entry] : utxo_set_) {
        const auto& script = entry.output.pubkey_script;
        bool is_p2pkh = script.size() == 25 &&
                        script[0] == std::byte{0x76} &&
                        script[1] == std::byte{0xA9} &&
                        script[2] == std::byte{0x14} &&
                        script[23] == std::byte{0x88} &&
                        script[24] == std::byte{0xAC};
                        
        if (is_p2pkh && std::equal(hash.begin(), hash.end(), script.begin() + 3)) {
            result.push_back({outpoint, entry});
        } else if (script.size() == hash.size() && std::equal(script.begin(), script.end(), hash.begin())) {
            // Fallback for old simple hash format
            result.push_back({outpoint, entry});
        }
    }
    return result;
}

auto Chain::hasUtxo(const TxOutPoint& outpoint) const noexcept -> bool {
    std::shared_lock lock(chain_mutex_);
    return utxo_set_.contains(outpoint);
}

auto Chain::getRandomUtxos(std::size_t count) const -> std::vector<TxOutPoint> {
    std::vector<TxOutPoint> decoys;
    std::shared_lock lock(chain_mutex_);
    
    if (utxo_set_.empty() || count == 0) return decoys;
    
    // In a production system, this should use a proper random selection mechanism
    // that doesn't iterate through the whole hash map (O(N)).
    // For simplicity here, we pseudo-randomly pick elements based on an iterator advance.
    auto it = utxo_set_.begin();
    for (std::size_t i = 0; i < count && i < utxo_set_.size(); ++i) {
        if (it == utxo_set_.end()) {
            it = utxo_set_.begin();
        }
        decoys.push_back(it->first);
        ++it;
    }
    
    return decoys;
}

auto Chain::currentDifficulty() const -> DifficultyTarget {
    std::shared_lock lock(chain_mutex_);
    if (blocks_.empty()) return 0x207fffff;
    return calculateNextDifficulty();
}

auto Chain::blockReward(BlockHeight height) noexcept -> Amount {
    Amount reward = kInitialBlockReward;
    auto halvings = height / kHalvingInterval;
    for (BlockHeight i = 0; i < halvings && reward > 0; ++i) {
        reward /= 2;
    }
    return reward;
}

auto Chain::addBlock(std::unique_ptr<Block> block) -> VoidResult {
    std::unique_lock lock(chain_mutex_);
    
    const auto hash = block->hash();
    if (block_index_.contains(hash)) {
        return makeError(ErrorCode::kDuplicateBlock);
    }
    
    // Validate block structurally
    if (auto res = validateBlock(*block); !res) {
        return res;
    }
    
    const auto current_tip = blocks_.back();
    const auto current_height = blocks_.size() - 1;
    
    // Simple case: extends current tip
    if (block->prevHash() == current_tip->hash()) {
        // Apply to UTXO
        auto undo_res = applyBlockToUtxo(*block, current_height + 1);
        if (!undo_res.has_value()) return std::unexpected(undo_res.error());
        
        auto shared_block = std::shared_ptr<const Block>(block.release());
        blocks_.push_back(shared_block);
        block_index_[hash] = shared_block;
        
        // Add to block tree
        BlockIndex* index = block_tree_.getIndex(hash);
        if (!index) {
            index = block_tree_.addHeader(shared_block->header());
        }
        if (index) {
            index->setBlockData(shared_block);
            block_tree_.setBestValidTip(index);
        }

        undo_blocks_.push_back(std::move(undo_res.value()));
        if (undo_blocks_.size() > kMaxReorgDepth) {
            undo_blocks_.pop_front();
        }
        
        chain_height_.store(current_height + 1);
        
        // Notify subscribers
        for (const auto& cb : on_block_accepted_) {
            cb(shared_block, current_height + 1);
        }
        
        resolveOrphans(hash);
        return {};
    }
    
    // Fork resolution
    if (block_index_.contains(block->prevHash())) {
        // Fork detected, logic for resolving is complex for Phase 5.
        // We will just reject it for now unless we implement full reorg logic.
        // For development friendly simple reorgs, we will implement it later or just reject.
        return makeError(ErrorCode::kNotImplemented, "Fork resolution not fully implemented yet");
    }
    
    // Orphan block
    orphan_blocks_[block->prevHash()] = std::move(block);
    return makeError(ErrorCode::kOrphanBlock);
}

auto Chain::calculateNextDifficulty() const -> DifficultyTarget {
    if (blocks_.empty()) return 0x207fffff;
    
    BlockHeight current_height = blocks_.size() - 1;
    if ((current_height + 1) % kRetargetInterval != 0) {
        return blocks_.back()->difficultyTarget();
    }
    
    BlockHeight first_block_height = current_height + 1 - kRetargetInterval;
    if (first_block_height >= blocks_.size()) first_block_height = 0;
    
    auto first_block = blocks_[first_block_height];
    auto last_block = blocks_.back();
    
    auto actual_timespan = last_block->timestamp() - first_block->timestamp();
    auto expected_timespan = kRetargetInterval * kTargetSpacing;
    
    // Clamp actual timespan to prevent extreme changes
    if (actual_timespan < expected_timespan / 4) actual_timespan = expected_timespan / 4;
    if (actual_timespan > expected_timespan * 4) actual_timespan = expected_timespan * 4;
    
    // In a real implementation we adjust the compact target (which requires big integer math).
    // For Phase 5 we will simply keep it constant.
    return last_block->difficultyTarget();
}

auto Chain::validateBlock(const Block& block) const -> VoidResult {
    if (auto res = block.validateStructure(); !res) return res;
    if (auto res = validatePoW(block); !res) return res;
    
    for (const auto& tx : block.transactions()) {
        if (auto res = validateTransaction(tx); !res) return res;
    }
    return {};
}

auto Chain::validateTransaction(const Transaction& tx) const -> VoidResult {
    if (tx.isCoinbase()) return {};
    
    Amount input_sum = 0;
    if (tx.version() >= 3) {
        for (size_t i = 0; i < tx.inputs().size(); ++i) {
            const auto& input = tx.inputs()[i];
            if (!input.key_image) return makeError(ErrorCode::kInvalidTxInput, "Missing key image");
            if (spent_key_images_.contains(*input.key_image)) {
                return makeError(ErrorCode::kInvalidTxInput, "Double spend detected (Key Image)");
            }
            // For RingCT, we don't know the exact UTXO being spent, so we can't sum input values easily
            // A Bulletproof would normally prove input_sum == output_sum without revealing values.
            // For this structural phase, we bypass the explicit value check.
        }
    } else {
        for (size_t i = 0; i < tx.inputs().size(); ++i) {
            const auto& input = tx.inputs()[i];
            auto it = utxo_set_.find(input.prev_output);
            if (it == utxo_set_.end()) {
                return makeError(ErrorCode::kInvalidTxInput, "UTXO not found");
            }
            
            // Check if it's a WASM Smart Contract (EUTXO model)
            if (it->second.output.datum.has_value() || input.redeemer.has_value()) {
                if (!input.redeemer.has_value()) {
                    return makeError(ErrorCode::kInvalidTxInput, "Missing redeemer for WASM contract");
                }
                
                // For WASM contracts, the pubkey_script contains the WASM binary
                vm::WasmHost host;
                if (!host.loadModule(it->second.output.pubkey_script)) {
                    return makeError(ErrorCode::kInvalidTxInput, "Failed to load WASM contract");
                }
                
                // Note: In a complete implementation, redeemer and datum would be passed to the VM
                // Currently WasmHost::executeContract takes the transaction for context
                if (!host.executeContract(tx)) {
                    return makeError(ErrorCode::kInvalidTxInput, "WASM contract execution failed");
                }
            } else {
                // Standard Bitcoin-style script evaluation
                if (auto res = ScriptInterpreter::evaluate(
                        input.signature_script,
                        it->second.output.pubkey_script,
                        tx,
                        static_cast<std::uint32_t>(i),
                        it->second.output.value); !res) {
                    LOG_WARN("Script evaluation failed on input " + std::to_string(i) +
                             " (sig_script=" + std::to_string(input.signature_script.size()) +
                             "B, pubkey_script=" + std::to_string(it->second.output.pubkey_script.size()) +
                             "B): " + std::string(res.error().message()));
                    return res;
                }
            }

            input_sum += it->second.output.value;
        }
    }
    
    if (tx.version() < 3) {
        Amount output_sum = 0;
        for (const auto& output : tx.outputs()) {
            output_sum += output.value;
        }
        
        if (input_sum < output_sum) {
            return makeError(ErrorCode::kInvalidTxOutput);
        }
    } else {
        // v3 RingCT: Sum verification is handled by Bulletproofs verifying that 
        // sum(Input Commitments) == sum(Output Commitments) + Fee * H.
        // For this phase, we assume the structural verification is sufficient.
    }
    
    return {};
}

void Chain::onBlockAccepted(BlockAcceptedCallback callback) {
    on_block_accepted_.push_back(std::move(callback));
}

void Chain::onForkSwitch(ForkSwitchCallback callback) {
    on_fork_switch_.push_back(std::move(callback));
}

auto Chain::validatePoW(const Block& block) const -> VoidResult {
    if (crypto::meetsDifficulty(block.hash(), block.difficultyTarget())) {
        return {};
    }
    return makeError(ErrorCode::kInsufficientPoW);
}

auto Chain::applyBlockToUtxo(const Block& block, BlockHeight height) -> Result<UndoBlock> {
    UndoBlock undo;
    undo.block_hash = block.hash();
    
    std::vector<std::pair<TxOutPoint, UtxoEntry>> added;
    std::vector<TxOutPoint> removed;

    for (const auto& tx : block.transactions()) {
        if (!tx.isCoinbase()) {
            if (tx.version() >= 3) {
                for (const auto& input : tx.inputs()) {
                    if (!input.key_image) return makeError(ErrorCode::kInvalidTxInput, "Missing key image");
                    
                    if (spent_key_images_.contains(*input.key_image)) {
                        return makeError(ErrorCode::kInvalidTxInput, "Double spend detected (Key Image)");
                    }
                    spent_key_images_.insert(*input.key_image);
                    undo.spent_key_images.push_back(*input.key_image);
                }
            } else {
                for (const auto& input : tx.inputs()) {
                    auto it = utxo_set_.find(input.prev_output);
                    if (it == utxo_set_.end()) {
                        return makeError(ErrorCode::kInvalidTxInput, "UTXO not found");
                    }
                    undo.spent_utxos.push_back({input.prev_output, it->second});
                    removed.push_back(input.prev_output);
                    utxo_set_.erase(it);
                }
            }
        }
        
        auto tx_hash = tx.hash();
        for (std::uint32_t i = 0; i < tx.outputs().size(); ++i) {
            TxOutPoint outpoint{tx_hash, i};
            UtxoEntry entry{tx.outputs()[i], height, tx.isCoinbase()};
            added.push_back({outpoint, entry});
            utxo_set_[outpoint] = std::move(entry);
        }
    }
    
    if (storage_) {
        if (auto res = storage_->applyUtxoDiff(added, removed); !res) {
            return makeError(ErrorCode::kStorageWriteFailed, "Failed to apply UTXO diff");
        }
    }
    
    return undo;
}

auto Chain::revertBlockFromUtxo(const Block& block, const UndoBlock& undo_data) -> VoidResult {
    std::vector<std::pair<TxOutPoint, UtxoEntry>> added;
    std::vector<TxOutPoint> removed;

    for (const auto& tx : block.transactions()) {
        auto tx_hash = tx.hash();
        for (std::uint32_t i = 0; i < tx.outputs().size(); ++i) {
            TxOutPoint outpoint{tx_hash, i};
            removed.push_back(outpoint);
            utxo_set_.erase(outpoint);
        }
    }
    
    for (const auto& spent : undo_data.spent_utxos) {
        added.push_back(spent);
        utxo_set_[spent.first] = spent.second;
    }
    
    for (const auto& ki : undo_data.spent_key_images) {
        spent_key_images_.erase(ki);
    }
    
    if (storage_) {
        if (auto res = storage_->applyUtxoDiff(added, removed); !res) {
            return makeError(ErrorCode::kStorageWriteFailed, "Failed to revert UTXO diff");
        }
    }
    
    return {};
}

void Chain::resolveOrphans(const Hash256& /*parent_hash*/) {
    // For Phase 5 we can stub this
}

auto Chain::computeRetargetDifficulty(BlockHeight /*height*/) const -> DifficultyTarget {
    return 0x207fffff;
}

}  // namespace blockchain::core
