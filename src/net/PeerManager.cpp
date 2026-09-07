// ==============================================================================
// BlockCore — PeerManager Implementation
// ==============================================================================

#include "blockcore/net/PeerManager.hpp"
#include "blockcore/util/Logger.hpp"

namespace blockchain::net {

void PeerManager::addPeer(std::shared_ptr<PeerSession> session) {
    if (!session) return;
    
    std::unique_lock lock(mutex_);
    peers_[session->endpointStr()] = session;
    LOG_INFO("Added peer: " + session->endpointStr() + " (Total: " + std::to_string(peers_.size()) + ")");
}

void PeerManager::removePeer(const std::string& endpoint) {
    std::unique_lock lock(mutex_);
    auto it = peers_.find(endpoint);
    if (it != peers_.end()) {
        it->second->close();
        peers_.erase(it);
        LOG_INFO("Removed peer: " + endpoint + " (Total: " + std::to_string(peers_.size()) + ")");
    }
}

auto PeerManager::getConnectedPeers() const -> std::vector<PeerInfo> {
    std::shared_lock lock(mutex_);
    std::vector<PeerInfo> info;
    info.reserve(peers_.size());
    for (const auto& [endpoint, session] : peers_) {
        info.push_back(session->info());
    }
    return info;
}

void PeerManager::broadcast(const WirePacket& packet) {
    std::shared_lock lock(mutex_);
    for (const auto& [endpoint, session] : peers_) {
        session->sendPacket(packet);
    }
}

void PeerManager::sendTo(const std::string& endpoint, const WirePacket& packet) {
    std::shared_lock lock(mutex_);
    auto it = peers_.find(endpoint);
    if (it != peers_.end()) {
        it->second->sendPacket(packet);
    }
}

void PeerManager::closeAll() {
    std::unique_lock lock(mutex_);
    for (auto& [endpoint, session] : peers_) {
        session->close();
    }
    peers_.clear();
}

}  // namespace blockchain::net
