#include "blockcore/core/BlockTree.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Checkpoints.hpp"
#include "blockcore/util/Logger.hpp"

namespace blockchain::core {

BlockTree::~BlockTree() = default;

void BlockTree::init(SharedBlock genesis_block) {
    std::unique_lock lock(rw_mutex_);
    
    auto hash = genesis_block->hash();
    auto index = std::make_unique<BlockIndex>(genesis_block->header(), 0, nullptr);
    index->setBlockData(genesis_block);
    index->setStatus(BlockStatus::kValid);
    
    genesis_ = index.get();
    best_header_tip_ = index.get();
    best_valid_tip_ = index.get();
    
    blocks_[hash] = std::move(index);
}

BlockIndex* BlockTree::getIndex(const Hash256& hash) const {
    std::shared_lock lock(rw_mutex_);
    auto it = blocks_.find(hash);
    if (it != blocks_.end()) {
        return it->second.get();
    }
    return nullptr;
}

BlockIndex* BlockTree::bestHeaderTip() const {
    std::shared_lock lock(rw_mutex_);
    return best_header_tip_;
}

BlockIndex* BlockTree::bestValidTip() const {
    std::shared_lock lock(rw_mutex_);
    return best_valid_tip_;
}

void BlockTree::setBestValidTip(BlockIndex* index) {
    std::unique_lock lock(rw_mutex_);
    if (!best_valid_tip_ || index->chainWork() > best_valid_tip_->chainWork()) {
        best_valid_tip_ = index;
    }
}

BlockIndex* BlockTree::addHeader(const BlockHeader& header) {
    std::unique_lock lock(rw_mutex_);
    
    auto hash = header.computeHash();
    
    // Check if we already have it
    if (blocks_.count(hash)) {
        return blocks_[hash].get();
    }
    
    // Find parent
    auto parent_it = blocks_.find(header.prev_hash);
    if (parent_it == blocks_.end()) {
        return nullptr; // Parent not found, cannot link
    }
    
    BlockIndex* parent = parent_it->second.get();
    BlockHeight height = parent->height() + 1;
    
    // Checkpoints Validation
    auto expected_hash = Checkpoints::getExpectedHash(height);
    if (expected_hash && *expected_hash != hash) {
        LOG_ERROR("Checkpoint mismatch at height " + std::to_string(height));
        return nullptr;
    }
    
    // TODO: Verify Proof of Work here (for now we assume basic validation done elsewhere or implicit)
    // In BlockCore, PoW is very basic right now in Phase 21.

    auto index = std::make_unique<BlockIndex>(header, height, parent);
    BlockIndex* raw_ptr = index.get();
    
    blocks_[hash] = std::move(index);
    
    // Update best header tip if this chain has more work
    if (!best_header_tip_ || raw_ptr->chainWork() > best_header_tip_->chainWork()) {
        best_header_tip_ = raw_ptr;
    }
    
    return raw_ptr;
}

BlockIndex* BlockTree::findCommonAncestor(BlockIndex* a, BlockIndex* b) const {
    std::shared_lock lock(rw_mutex_);
    
    if (!a || !b) return nullptr;
    
    // Walk back the higher index until they are at the same height
    while (a->height() > b->height()) {
        a = a->prev();
        if (!a) return nullptr;
    }
    while (b->height() > a->height()) {
        b = b->prev();
        if (!b) return nullptr;
    }
    
    // Now walk back together until they meet
    while (a && b && a != b) {
        a = a->prev();
        b = b->prev();
    }
    
    return a; // Will be nullptr if they don't meet (which shouldn't happen if they share genesis)
}

} // namespace blockchain::core
