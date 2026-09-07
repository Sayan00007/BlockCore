#pragma once

// ==============================================================================
// BlockCore — PeerManager
// ==============================================================================
//
// Thread-safe registry of all active PeerSession instances.
// Handles broadcasting and routing to peers.
//
// ==============================================================================

#include "blockcore/net/PeerSession.hpp"
#include "blockcore/core/Block.hpp"
#include "blockcore/core/Transaction.hpp"

#include <memory>
#include <shared_mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace blockchain::net {

class PeerManager {
public:
    PeerManager() = default;
    ~PeerManager() = default;

    // Non-copyable, non-movable
    PeerManager(const PeerManager&) = delete;
    PeerManager& operator=(const PeerManager&) = delete;
    PeerManager(PeerManager&&) = delete;
    PeerManager& operator=(PeerManager&&) = delete;

    /// Add a new peer session
    void addPeer(std::shared_ptr<PeerSession> session);

    /// Remove a peer session by endpoint
    void removePeer(const std::string& endpoint);

    /// Get a snapshot of connected peers
    [[nodiscard]] auto getConnectedPeers() const -> std::vector<PeerInfo>;

    /// Broadcast a packet to all connected peers
    void broadcast(const WirePacket& packet);

    /// Send a packet to a specific peer
    void sendTo(const std::string& endpoint, const WirePacket& packet);
    
    /// Disconnect all peers
    void closeAll();

private:
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<PeerSession>> peers_;
};

}  // namespace blockchain::net
