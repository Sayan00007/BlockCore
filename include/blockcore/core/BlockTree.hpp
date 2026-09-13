#pragma once

#include "blockcore/core/BlockIndex.hpp"
#include <unordered_map>
#include <vector>
#include <mutex>
#include <optional>
#include <memory>
#include <shared_mutex>

namespace blockchain::core {

class BlockTree {
public:
    BlockTree() = default;
    ~BlockTree();

    // Non-copyable
    BlockTree(const BlockTree&) = delete;
    BlockTree& operator=(const BlockTree&) = delete;

    /// Initialize the tree with the genesis block
    void init(SharedBlock genesis_block);

    /// Try to add a new header to the tree. 
    /// Returns the newly created BlockIndex if successful, or nullptr if parent is missing or PoW is invalid.
    BlockIndex* addHeader(const BlockHeader& header);

    /// Find an index by hash
    BlockIndex* getIndex(const Hash256& hash) const;

    /// Get the tip of the longest header chain (may not have block data yet)
    BlockIndex* bestHeaderTip() const;

    /// Get the tip of the longest valid chain (has full block data and validated)
    BlockIndex* bestValidTip() const;

    /// Find common ancestor between two indices
    BlockIndex* findCommonAncestor(BlockIndex* a, BlockIndex* b) const;

    /// Update the valid tip after a block body is validated
    void setBestValidTip(BlockIndex* index);

private:
    mutable std::shared_mutex rw_mutex_;

    std::unordered_map<Hash256, std::unique_ptr<BlockIndex>, Hash256Hash> blocks_;
    
    BlockIndex* genesis_{nullptr};
    BlockIndex* best_header_tip_{nullptr};
    BlockIndex* best_valid_tip_{nullptr};
};

} // namespace blockchain::core
