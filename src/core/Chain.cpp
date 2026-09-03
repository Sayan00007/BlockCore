// ==============================================================================
// BlockCore — Chain Implementation (STUB — Phase 5)
// ==============================================================================
//
// This file is a placeholder. The Chain implementation will be done in Phase 5.
// A minimal stub is provided so the project compiles with the current CMakeLists.
//
// ==============================================================================

#include "blockcore/core/Chain.hpp"

namespace blockchain::core {

// Stub constructor/destructor — Phase 5 will provide full implementation
Chain::Chain() = default;
Chain::~Chain() = default;

auto Chain::initialize(std::shared_ptr<IStorageEngine> /*storage*/) -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Chain::initialize not yet implemented");
}

auto Chain::height() const noexcept -> BlockHeight { return chain_height_.load(); }

auto Chain::tip() const -> SharedBlock {
    std::shared_lock lock(chain_mutex_);
    return blocks_.empty() ? nullptr : blocks_.back();
}

auto Chain::getBlockByHash(const Hash256& /*hash*/) const -> std::optional<SharedBlock> {
    return std::nullopt;
}

auto Chain::getBlockByHeight(BlockHeight /*height*/) const -> std::optional<SharedBlock> {
    return std::nullopt;
}

auto Chain::getHeaderByHeight(BlockHeight /*height*/) const -> std::optional<BlockHeader> {
    return std::nullopt;
}

auto Chain::getHashByHeight(BlockHeight /*height*/) const -> std::optional<Hash256> {
    return std::nullopt;
}

auto Chain::containsBlock(const Hash256& /*hash*/) const noexcept -> bool {
    return false;
}

auto Chain::getUtxo(const TxOutPoint& /*outpoint*/) const -> std::optional<UtxoEntry> {
    return std::nullopt;
}

auto Chain::hasUtxo(const TxOutPoint& /*outpoint*/) const noexcept -> bool {
    return false;
}

auto Chain::currentDifficulty() const -> DifficultyTarget {
    return 0x1f00ffff;
}

auto Chain::blockReward(BlockHeight height) noexcept -> Amount {
    Amount reward = kInitialBlockReward;
    auto halvings = height / kHalvingInterval;
    for (BlockHeight i = 0; i < halvings && reward > 0; ++i) {
        reward /= 2;
    }
    return reward;
}

auto Chain::addBlock(std::unique_ptr<Block> /*block*/) -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Chain::addBlock not yet implemented");
}

auto Chain::calculateNextDifficulty() const -> DifficultyTarget {
    return 0x1f00ffff;
}

auto Chain::validateBlock(const Block& /*block*/) const -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Chain::validateBlock not yet implemented");
}

auto Chain::validateTransaction(const Transaction& /*tx*/) const -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Chain::validateTransaction not yet implemented");
}

void Chain::onBlockAccepted(BlockAcceptedCallback /*callback*/) {}
void Chain::onForkSwitch(ForkSwitchCallback /*callback*/) {}

auto Chain::validatePoW(const Block& /*block*/) const -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Not yet implemented");
}

auto Chain::applyBlockToUtxo(const Block& /*block*/, BlockHeight /*height*/) -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Not yet implemented");
}

auto Chain::revertBlockFromUtxo(const Block& /*block*/) -> VoidResult {
    return makeError(ErrorCode::kNotImplemented, "Not yet implemented");
}

void Chain::resolveOrphans(const Hash256& /*parent_hash*/) {}

auto Chain::computeRetargetDifficulty(BlockHeight /*height*/) const -> DifficultyTarget {
    return 0x1f00ffff;
}

}  // namespace blockchain::core
