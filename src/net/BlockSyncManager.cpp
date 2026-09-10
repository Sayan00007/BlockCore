// ==============================================================================
// BlockCore — BlockSyncManager Implementation
// ==============================================================================

#include "blockcore/net/BlockSyncManager.hpp"
#include "blockcore/util/Logger.hpp"

namespace blockchain::net {

BlockSyncManager::BlockSyncManager(core::Chain& chain)
    : chain_(chain) {}

void BlockSyncManager::startSync(std::shared_ptr<PeerSession> peer, BlockHeight peer_height) {
    if (!peer) return;

    std::lock_guard<std::mutex> lock(sync_mutex_);
    
    // Check if we are already syncing with this peer or someone else
    if (is_syncing_.load()) {
        return;
    }

    auto current_height = chain_.height();
    if (current_height >= peer_height) {
        // We are already caught up or ahead
        return;
    }

    LOG_INFO("Starting IBD (Initial Block Download) with peer " + peer->endpointStr() + 
             ". Target height: " + std::to_string(peer_height) + ", Our height: " + std::to_string(current_height));

    sync_peer_ = peer;
    target_height_ = peer_height;
    is_syncing_.store(true);
    inflight_requests_ = 0;

    // Clear any stale state
    while (!pending_hashes_.empty()) {
        pending_hashes_.pop();
    }

    requestNextBatch();
}

void BlockSyncManager::requestNextBatch() {
    // Requires sync_mutex_ to be held by caller
    if (!sync_peer_) return;

    auto current_height = chain_.height();
    if (current_height >= target_height_) {
        LOG_INFO("IBD complete. Caught up to height " + std::to_string(current_height));
        is_syncing_.store(false);
        sync_peer_ = nullptr;
        return;
    }

    // Ask for the next batch of hashes starting from our current height + 1
    auto next_height = current_height + 1;
    
    // Limit to kBatchSize or the remaining blocks
    auto count = std::min<std::uint64_t>(kBatchSize, target_height_ - current_height);

    LOG_INFO("Sync: Requesting " + std::to_string(count) + " block hashes from height " + std::to_string(next_height));

    auto packet = WirePacket::createGetBlocks(next_height, static_cast<std::uint16_t>(count));
    sync_peer_->sendPacket(packet);
}

void BlockSyncManager::onInvBlock(std::shared_ptr<PeerSession> peer, const std::vector<Hash256>& hashes) {
    std::lock_guard<std::mutex> lock(sync_mutex_);

    if (!is_syncing_.load() || peer != sync_peer_) {
        // Ignore inv blocks from non-sync peers during IBD
        return;
    }

    LOG_INFO("Sync: Received inventory with " + std::to_string(hashes.size()) + " block hashes");

    for (const auto& hash : hashes) {
        pending_hashes_.push(hash);
    }

    // Immediately start requesting blocks
    while (inflight_requests_ < kMaxInflight && !pending_hashes_.empty()) {
        auto hash = pending_hashes_.front();
        pending_hashes_.pop();

        sync_peer_->sendPacket(WirePacket::createGetData(hash));
        inflight_requests_++;
    }
    
    if (inflight_requests_ == 0 && pending_hashes_.empty()) {
        // We received an empty inv or have finished downloading this batch
        requestNextBatch();
    }
}

void BlockSyncManager::onBlockData(std::shared_ptr<PeerSession> peer, std::unique_ptr<core::Block> block) {
    bool request_more = false;

    {
        std::lock_guard<std::mutex> lock(sync_mutex_);
        if (is_syncing_.load() && peer == sync_peer_) {
            if (inflight_requests_ > 0) {
                inflight_requests_--;
            }
        }
    }

    // Validate and insert the block
    auto height_before = chain_.height();
    auto res = chain_.addBlock(std::move(block));
    
    if (!res) {
        if (res.error() == ErrorCode::kOrphanBlock || res.error() == ErrorCode::kDuplicateBlock) {
            LOG_WARN("IBD: Ignored broadcast block during sync (code " + std::to_string(static_cast<int>(res.error().code())) + ")");
            return;
        }

        LOG_WARN("IBD block rejected: " + std::string(res.error().message()) + " code: " + std::to_string(static_cast<int>(res.error().code())));
        
        std::lock_guard<std::mutex> lock(sync_mutex_);
        is_syncing_.store(false);
        sync_peer_ = nullptr;
        return;
    } else {
        auto height_after = chain_.height();
        if (height_after > height_before && (height_after % 100 == 0 || height_after == target_height_)) {
            LOG_INFO("Sync: Downloaded and verified up to block " + std::to_string(height_after));
        }
    }

    // Check if we need to request more blocks
    {
        std::lock_guard<std::mutex> lock(sync_mutex_);
        if (is_syncing_.load() && peer == sync_peer_) {
            // Refill the inflight queue
            while (inflight_requests_ < kMaxInflight && !pending_hashes_.empty()) {
                auto hash = pending_hashes_.front();
                pending_hashes_.pop();

                sync_peer_->sendPacket(WirePacket::createGetData(hash));
                inflight_requests_++;
            }

            // If we have no more pending hashes and no inflight requests, request the next batch
            if (inflight_requests_ == 0 && pending_hashes_.empty()) {
                request_more = true;
            }
        }
    }

    if (request_more) {
        std::lock_guard<std::mutex> lock(sync_mutex_);
        if (is_syncing_.load() && peer == sync_peer_) {
            requestNextBatch();
        }
    }
}

auto BlockSyncManager::isSyncing() const noexcept -> bool {
    return is_syncing_.load();
}

}  // namespace blockchain::net
