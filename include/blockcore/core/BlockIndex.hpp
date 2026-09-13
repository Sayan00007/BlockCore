#pragma once

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"

#include <memory>
#include <atomic>

namespace blockchain::core {

/// Defines the status of a block in the BlockTree
enum class BlockStatus : std::uint8_t {
    kHeaderOnly = 0, ///< We only have the header, validated PoW/difficulty
    kValid = 1,      ///< We have the full block and it passed all consensus checks
    kInvalid = 2     ///< The block or its descendants are invalid
};

/// A node in the BlockTree representing a block's position and status in the chain topology.
class BlockIndex {
public:
    // --- Construction ---
    BlockIndex(BlockHeader header, BlockHeight height, BlockIndex* prev = nullptr)
        : header_(std::move(header)),
          block_hash_(header_.computeHash()),
          height_(height),
          prev_(prev),
          status_(BlockStatus::kHeaderOnly),
          chain_work_(0) {
        
        // Simple chain work calculation (in reality, requires uint256 math)
        // For BlockCore's simplified difficulty, we'll just add the inverse of the target
        std::uint64_t work = (header_.difficulty_target > 0) ? (0xFFFFFFFFFFFFFFFF / header_.difficulty_target) : 0;
        chain_work_ = prev ? (prev->chainWork() + work) : work;
    }

    // --- Accessors ---
    [[nodiscard]] auto header() const noexcept -> const BlockHeader& { return header_; }
    [[nodiscard]] auto blockHash() const noexcept -> const Hash256& { return block_hash_; }
    [[nodiscard]] auto prevHash() const noexcept -> const Hash256& { return header_.prev_hash; }
    [[nodiscard]] auto height() const noexcept -> BlockHeight { return height_; }
    [[nodiscard]] auto prev() const noexcept -> BlockIndex* { return prev_; }
    [[nodiscard]] auto status() const noexcept -> BlockStatus { return status_.load(); }
    [[nodiscard]] auto chainWork() const noexcept -> std::uint64_t { return chain_work_; }
    [[nodiscard]] auto blockData() const noexcept -> SharedBlock { return block_data_; }

    // --- State mutations ---
    void setStatus(BlockStatus s) noexcept { status_.store(s); }
    
    void setBlockData(SharedBlock block) noexcept {
        block_data_ = std::move(block);
        if (block_data_) {
            setStatus(BlockStatus::kValid);
        }
    }

private:
    BlockHeader header_;
    Hash256 block_hash_;
    BlockHeight height_;
    BlockIndex* prev_;
    
    std::atomic<BlockStatus> status_;
    std::uint64_t chain_work_;       // Accumulated PoW from genesis to this block
    
    SharedBlock block_data_{nullptr}; // Only set if status >= kValid
};

} // namespace blockchain::core
