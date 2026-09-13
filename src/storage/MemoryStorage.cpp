// ==============================================================================
// BlockCore — MemoryStorage Implementation
// ==============================================================================

#include "blockcore/storage/MemoryStorage.hpp"

#include <string>

namespace blockchain::core {

auto MemoryStorage::open(std::string_view /*path*/) -> VoidResult {
    std::scoped_lock lock(mutex_);
    is_open_ = true;
    return {};
}

void MemoryStorage::close() {
    std::scoped_lock lock(mutex_);
    is_open_ = false;
    blocks_by_hash_.clear();
    blocks_by_height_.clear();
    metadata_.clear();
}

auto MemoryStorage::isOpen() const noexcept -> bool {
    std::scoped_lock lock(mutex_);
    return is_open_;
}

auto MemoryStorage::storeBlock(const SharedBlock& block,
                                BlockHeight height) -> VoidResult {
    std::scoped_lock lock(mutex_);
    if (!is_open_) {
        return makeError(ErrorCode::kNotFound, "Storage is not open");
    }

    auto hash = block->hash();
    blocks_by_hash_[hash] = block;

    // Extend height vector if needed
    if (height >= blocks_by_height_.size()) {
        blocks_by_height_.resize(height + 1);
    }
    blocks_by_height_[height] = block;

    return {};
}

auto MemoryStorage::loadBlock(const Hash256& hash) -> Result<SharedBlock> {
    std::scoped_lock lock(mutex_);
    if (!is_open_) {
        return makeError(ErrorCode::kNotFound, "Storage is not open");
    }

    auto it = blocks_by_hash_.find(hash);
    if (it == blocks_by_hash_.end()) {
        return makeError(ErrorCode::kNotFound, "Block not found");
    }
    return it->second;
}

auto MemoryStorage::loadBlockByHeight(BlockHeight height) -> Result<SharedBlock> {
    std::scoped_lock lock(mutex_);
    if (!is_open_) {
        return makeError(ErrorCode::kNotFound, "Storage is not open");
    }

    if (height >= blocks_by_height_.size() || !blocks_by_height_[height]) {
        return makeError(ErrorCode::kNotFound, "No block at height");
    }
    return blocks_by_height_[height];
}

auto MemoryStorage::hasBlock(const Hash256& hash) const noexcept -> bool {
    std::scoped_lock lock(mutex_);
    return blocks_by_hash_.contains(hash);
}

auto MemoryStorage::lastBlockHeight() const -> std::optional<BlockHeight> {
    std::scoped_lock lock(mutex_);
    if (blocks_by_height_.empty()) return std::nullopt;
    return static_cast<BlockHeight>(blocks_by_height_.size() - 1);
}

auto MemoryStorage::storeMetadata(std::string_view key,
                                   ByteSpan value) -> VoidResult {
    std::scoped_lock lock(mutex_);
    if (!is_open_) {
        return makeError(ErrorCode::kNotFound, "Storage is not open");
    }

    metadata_[std::string(key)] = ByteVec(value.begin(), value.end());
    return {};
}

auto MemoryStorage::loadMetadata(std::string_view key) -> Result<ByteVec> {
    std::scoped_lock lock(mutex_);
    if (!is_open_) {
        return makeError(ErrorCode::kNotFound, "Storage is not open");
    }

    auto it = metadata_.find(std::string(key));
    if (it == metadata_.end()) {
        return makeError(ErrorCode::kNotFound, "Metadata key not found");
    }
    return it->second;
}

auto MemoryStorage::flush() -> VoidResult {
    // No-op for memory storage
    return {};
}

auto MemoryStorage::applyUtxoDiff(const std::vector<std::pair<TxOutPoint, UtxoEntry>>& /*added*/,
                                  const std::vector<TxOutPoint>& /*removed*/) -> VoidResult {
    // Memory storage doesn't persist UTXOs in this mock implementation
    return {};
}

}  // namespace blockchain::core
