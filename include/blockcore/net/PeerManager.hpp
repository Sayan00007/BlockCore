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
#include <unordered_set>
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
    PeerManager();
    ~PeerManager() = default;

    // Non-copyable, non-movable
    PeerManager(const PeerManager&) = delete;
    PeerManager& operator=(const PeerManager&) = delete;
    PeerManager(PeerManager&&) = delete;
    PeerManager& operator=(PeerManager&&) = delete;

    /// Add a new peer session
    void addPeer(std::shared_ptr<PeerSession> session);

    /// Check if the manager has reached the maximum number of peers
    [[nodiscard]] auto isFull() const -> bool;

    static constexpr std::size_t kMaxPeers = 125;

    /// Remove a peer session by endpoint
    void removePeer(const std::string& endpoint);

    /// Get a snapshot of connected peers
    [[nodiscard]] auto getConnectedPeers() const -> std::vector<PeerInfo>;

    /// Get a list of known peer addresses as endpoints (host:port)
    [[nodiscard]] auto getKnownAddresses() const -> std::vector<std::string>;

    /// Add a known address manually (for instance, via Addr packet)
    void addKnownAddress(const std::string& endpoint);

    /// Ban an IP address
    void banAddress(const std::string& ip);

    /// Check if an IP is banned
    [[nodiscard]] auto isBanned(const std::string& ip) const -> bool;

    /// Load the ban list from a file
    void loadBanList(const std::string& filepath);

    /// Save the ban list to a file
    void saveBanList() const;

    /// Broadcast a packet to all connected peers
    void broadcast(const WirePacket& packet);

    /// Send a packet to a specific peer
    void sendTo(const std::string& endpoint, const WirePacket& packet);
    
    /// Disconnect all peers
    void closeAll();

private:
    mutable std::shared_mutex mutex_;
    std::unordered_map<std::string, std::shared_ptr<PeerSession>> peers_;
    std::unordered_set<std::string> banned_ips_;
    std::unordered_set<std::string> known_addresses_;
    std::string banlist_filepath_;
};

}  // namespace blockchain::net
