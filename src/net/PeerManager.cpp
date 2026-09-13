// ==============================================================================
// BlockCore — PeerManager Implementation
// ==============================================================================

#include "blockcore/net/PeerManager.hpp"
#include "blockcore/core/NetworkParams.hpp"
#include <fstream>
#include <iostream>
#include "blockcore/util/Logger.hpp"

namespace blockchain::net {

PeerManager::PeerManager() {
    // Seed the known addresses with the active network's seed nodes
    const auto& seeds = core::NetworkParams::active().seedNodes();
    for (const auto& seed : seeds) {
        // Construct endpoint string with default port if missing
        std::string endpoint = seed;
        if (endpoint.find(':') == std::string::npos) {
            endpoint += ":" + std::to_string(core::NetworkParams::active().defaultPort());
        }
        known_addresses_.insert(endpoint);
    }
}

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

auto PeerManager::isFull() const -> bool {
    std::shared_lock lock(mutex_);
    return peers_.size() >= kMaxPeers;
}

auto PeerManager::getConnectedPeers() const -> std::vector<PeerInfo> {
    std::shared_lock lock(mutex_);
    std::vector<PeerInfo> result;
    result.reserve(peers_.size());
    for (const auto& [_, session] : peers_) {
        result.push_back(session->info());
    }
    return result;
}

auto PeerManager::getKnownAddresses() const -> std::vector<std::string> {
    std::shared_lock lock(mutex_);
    std::vector<std::string> result;
    result.reserve(known_addresses_.size());
    for (const auto& endpoint : known_addresses_) {
        result.push_back(endpoint);
    }
    return result;
}

void PeerManager::addKnownAddress(const std::string& endpoint) {
    std::unique_lock lock(mutex_);
    known_addresses_.insert(endpoint);
}

void PeerManager::banAddress(const std::string& ip) {
    {
        std::unique_lock lock(mutex_);
        banned_ips_.insert(ip);
    }
    saveBanList();
    
    // Disconnect peers from this IP
    std::unique_lock lock2(mutex_);
    for (auto it = peers_.begin(); it != peers_.end();) {
        if (it->first.find(ip) == 0) {
            it->second->close();
            it = peers_.erase(it);
        } else {
            ++it;
        }
    }
}

auto PeerManager::isBanned(const std::string& ip) const -> bool {
    std::shared_lock lock(mutex_);
    return banned_ips_.contains(ip);
}

void PeerManager::loadBanList(const std::string& filepath) {
    std::unique_lock lock(mutex_);
    banlist_filepath_ = filepath;
    banned_ips_.clear();
    
    std::ifstream file(filepath);
    std::string ip;
    while (std::getline(file, ip)) {
        if (!ip.empty()) {
            banned_ips_.insert(ip);
        }
    }
}

void PeerManager::saveBanList() const {
    std::shared_lock lock(mutex_);
    if (banlist_filepath_.empty()) return;
    
    std::ofstream file(banlist_filepath_);
    for (const auto& ip : banned_ips_) {
        file << ip << "\n";
    }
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
