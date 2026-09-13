// ==============================================================================
// BlockCore - BlockSyncManager Implementation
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

    LOG_INFO("Starting IBD (Headers-First Sync) with peer " + peer->endpointStr() + 
             ". Target height: " + std::to_string(peer_height) + ", Our height: " + std::to_string(current_height));

    sync_peer_ = peer;
    target_height_ = peer_height;
    is_syncing_.store(true);
    inflight_requests_ = 0;

    // Clear any stale state
    while (!pending_hashes_.empty()) {
        pending_hashes_.pop();
    }

    requestNextHeadersBatch();
}

void BlockSyncManager::requestNextHeadersBatch() {
    // Requires sync_mutex_ to be held by caller
    if (!sync_peer_) return;

    // We use our best header tip as the locator
    auto* tip_index = chain_.blockTree().bestHeaderTip();
    auto current_height = tip_index ? tip_index->height() : 0;
    
    if (current_height >= target_height_) {
        LOG_INFO("Header sync complete. Caught up to height " + std::to_string(current_height) + ". Requesting missing block bodies...");
        requestMissingBlockBodies();
        return;
    }

    LOG_INFO("Sync: Requesting headers starting from height " + std::to_string(current_height));

    // For simplicity, we just send the tip hash as the locator and an empty stop hash.
    std::vector<Hash256> locators;
    if (tip_index) locators.push_back(tip_index->blockHash());
    else locators.push_back(Hash256{}); // genesis hash if tree is empty

    auto packet = WirePacket::createGetHeaders(locators, Hash256{});
    sync_peer_->sendPacket(packet);
}

void BlockSyncManager::onHeaders(std::shared_ptr<PeerSession> peer, const std::vector<core::BlockHeader>& headers) {
    std::lock_guard<std::mutex> lock(sync_mutex_);

    if (!is_syncing_.load() || peer != sync_peer_) {
        return; // Ignore headers from non-sync peers during IBD
    }

    LOG_INFO("Sync: Received batch of " + std::to_string(headers.size()) + " headers.");

    if (headers.empty()) {
        // No more headers
        requestMissingBlockBodies();
        return;
    }

    // Add headers to the block tree
    for (const auto& header : headers) {
        auto* index = chain_.blockTree().addHeader(header);
        if (!index) {
            LOG_ERROR("Sync: Failed to add header to block tree. PoW invalid, checkpoint mismatch, or disconnected.");
            is_syncing_.store(false);
            sync_peer_ = nullptr;
            return;
        }
        
        // If we only have the header, queue it for data download
        if (index->status() == core::BlockStatus::kHeaderOnly) {
            pending_hashes_.push(index->blockHash());
        }
    }

    // Request next batch of headers
    requestNextHeadersBatch();
}

void BlockSyncManager::requestMissingBlockBodies() {
    // Requires sync_mutex_ to be held by caller
    
    if (pending_hashes_.empty()) {
        LOG_INFO("IBD fully complete. All blocks downloaded and verified.");
        is_syncing_.store(false);
        sync_peer_ = nullptr;
        return;
    }

    while (inflight_requests_ < kMaxInflight && !pending_hashes_.empty()) {
        auto hash = pending_hashes_.front();
        pending_hashes_.pop();

        // In a fully developed node, we would load balance this across all connected peers.
        // For now, we request from the sync peer.
        if (sync_peer_) {
            sync_peer_->sendPacket(WirePacket::createGetData(hash));
            inflight_requests_++;
        }
    }
}

void BlockSyncManager::onInvBlock(std::shared_ptr<PeerSession> peer, const std::vector<Hash256>& hashes) {
    std::lock_guard<std::mutex> lock(sync_mutex_);

    if (!is_syncing_.load()) {
        // If not syncing, we request blocks immediately (standard operation)
        for (const auto& hash : hashes) {
            if (!chain_.containsBlock(hash)) {
                peer->sendPacket(WirePacket::createGetData(hash));
            }
        }
    }
}

void BlockSyncManager::onBlockData(std::shared_ptr<PeerSession> peer, std::unique_ptr<core::Block> block) {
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
        if (res.error().code() == ErrorCode::kOrphanBlock || res.error().code() == ErrorCode::kDuplicateBlock) {
            // Ignored harmlessly
        } else {
            LOG_WARN("IBD block rejected: " + std::string(res.error().message()) + " code: " + std::to_string(static_cast<int>(res.error().code())));
        }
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
            requestMissingBlockBodies();
        }
    }
}

auto BlockSyncManager::isSyncing() const noexcept -> bool {
    return is_syncing_.load();
}

}  // namespace blockchain::net
