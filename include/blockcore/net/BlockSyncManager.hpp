#pragma once

// ==============================================================================
// BlockCore — BlockSyncManager
// ==============================================================================
//
// Orchestrates Initial Block Download (IBD) — when a newly started node
// connects to a peer that has a longer chain, it requests and downloads
// the missing blocks in batches.
//
// Protocol flow:
//   1. After handshake, detect height gap (peer.best_height > chain.height)
//   2. Send kGetBlocks(our_height + 1, batch_size) to the peer
//   3. Peer replies with kInvBlock (list of hashes)
//   4. For each hash, send kGetData to request the full block
//   5. Insert received blocks into Chain::addBlock()
//   6. Repeat from step 2 until caught up
//
// ==============================================================================

#include "blockcore/core/Chain.hpp"
#include "blockcore/net/PeerSession.hpp"
#include "blockcore/net/WireProtocol.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <queue>
#include <vector>

namespace blockchain::net {

class BlockSyncManager {
public:
    explicit BlockSyncManager(core::Chain& chain);
    ~BlockSyncManager() = default;

    // Non-copyable, non-movable
    BlockSyncManager(const BlockSyncManager&) = delete;
    BlockSyncManager& operator=(const BlockSyncManager&) = delete;
    BlockSyncManager(BlockSyncManager&&) = delete;
    BlockSyncManager& operator=(BlockSyncManager&&) = delete;

    /// Start synchronization with a peer that has a longer chain
    void startSync(std::shared_ptr<PeerSession> peer, BlockHeight peer_height);

    /// Called when we receive a kHeaders response
    void onHeaders(std::shared_ptr<PeerSession> peer, const std::vector<core::BlockHeader>& headers);

    /// Called when we receive a kInvBlock response with block hashes
    void onInvBlock(std::shared_ptr<PeerSession> peer, const std::vector<Hash256>& hashes);

    /// Called when we receive a full block from a kGetData request
    void onBlockData(std::shared_ptr<PeerSession> peer, std::unique_ptr<core::Block> block);

    /// Check if IBD is in progress
    [[nodiscard]] auto isSyncing() const noexcept -> bool;

    /// Maximum number of block headers/hashes to request per batch
    static constexpr std::uint16_t kBatchSize = 2000;

private:
    /// Request the next batch of block headers from the sync peer
    void requestNextHeadersBatch();

    /// Request missing block bodies from any peer
    void requestMissingBlockBodies();

    core::Chain& chain_;

    mutable std::mutex sync_mutex_;
    std::atomic<bool> is_syncing_{false};

    std::shared_ptr<PeerSession> sync_peer_;
    BlockHeight target_height_{0};

    /// Queue of block hashes we need to download
    std::queue<Hash256> pending_hashes_;

    /// Number of blocks currently being downloaded (awaiting kBlock response)
    std::uint32_t inflight_requests_{0};

    /// Maximum concurrent download requests
    static constexpr std::uint32_t kMaxInflight = 16;
};

}  // namespace blockchain::net
