// ==============================================================================
// BlockCore — AsioNetworkProtocol Implementation
// ==============================================================================

#include "blockcore/net/AsioNetworkProtocol.hpp"
#include "blockcore/core/NetworkParams.hpp"
#include "blockcore/util/Logger.hpp"

namespace blockchain::net {

AsioNetworkProtocol::AsioNetworkProtocol(core::Chain& chain, core::Mempool& mempool, util::ThreadPool& workers)
    : ping_timer_(ioc_),
      workers_(workers),
      sync_manager_(chain),
      dispatcher_(chain, mempool, sync_manager_),
      server_(ioc_, manager_, dispatcher_),
      client_(ioc_, manager_, dispatcher_, [&chain]() { return chain.height(); })
{
    // Setup discovery callbacks
    dispatcher_.setDiscoveryCallbacks(
        [this]() { return manager_.getKnownAddresses(); },
        [this](const std::string& host, std::uint16_t port) { connectToPeer(host, port); },
        [this](const std::string& addr) { manager_.addKnownAddress(addr); }
    );
}

void AsioNetworkProtocol::connectToPeer(const std::string& host, std::uint16_t port) {
    if (!is_running_) return;
    client_.connect(host, port);
}

AsioNetworkProtocol::~AsioNetworkProtocol() {
    stop();
}

auto AsioNetworkProtocol::start(std::uint16_t listen_port, std::span<const std::string> seed_nodes) -> VoidResult {
    bool expected = false;
    if (!is_running_.compare_exchange_strong(expected, true)) {
        return makeError(ErrorCode::kUnknown, "Network protocol already running");
    }

    // Load ban list
    manager_.loadBanList("banlist.txt");

    try {
        server_.start(listen_port);
    } catch (const std::exception& e) {
        is_running_ = false;
        return makeError(ErrorCode::kUnknown, std::string("Failed to start server: ") + e.what());
    }

    for (const auto& seed : seed_nodes) {
        auto pos = seed.find(':');
        if (pos != std::string::npos) {
            std::string host = seed.substr(0, pos);
            std::uint16_t port = static_cast<std::uint16_t>(std::stoi(seed.substr(pos + 1)));
            client_.connect(host, port);
        } else {
            client_.connect(seed, core::NetworkParams::active().defaultPort());
        }
    }

    // Dial known addresses (which includes hardcoded seeds from PeerManager initialization)
    for (const auto& addr : manager_.getKnownAddresses()) {
        auto pos = addr.find(':');
        if (pos != std::string::npos) {
            std::string host = addr.substr(0, pos);
            std::uint16_t port = static_cast<std::uint16_t>(std::stoi(addr.substr(pos + 1)));
            client_.connect(host, port);
        }
    }

    // Start periodic ping timer
    startPingTimer();

    // Run the io_context on the thread pool
    for (std::size_t i = 0; i < workers_.workerCount(); ++i) {
        workers_.submit([this]() {
            ioc_.run();
        });
    }

    return {};
}

void AsioNetworkProtocol::startPingTimer() {
    ping_timer_.expires_after(std::chrono::seconds(60));
    ping_timer_.async_wait([this](std::error_code ec) {
        if (ec) return;

        if (is_running_) {
            // Generate a random nonce or just use timestamp
            std::uint64_t nonce = static_cast<std::uint64_t>(std::time(nullptr));
            auto ping_packet = WirePacket::createPing(nonce);
            manager_.broadcast(ping_packet);

            startPingTimer();
        }
    });
}

void AsioNetworkProtocol::stop() {
    if (is_running_.exchange(false)) {
        ping_timer_.cancel();
        manager_.closeAll();
        server_.stop();
        ioc_.stop();
    }
}

auto AsioNetworkProtocol::isRunning() const noexcept -> bool {
    return is_running_.load();
}

void AsioNetworkProtocol::broadcastBlock(const core::SharedBlock& block) {
    if (!block) return;
    ByteVec payload;
    block->serialize(payload);
    auto packet = WirePacket(MessageType::kBlock, std::move(payload));
    manager_.broadcast(packet);
}

void AsioNetworkProtocol::broadcastTransaction(const core::Transaction& tx) {
    ByteVec payload;
    tx.serialize(payload);
    auto packet = WirePacket(MessageType::kTx, std::move(payload));
    manager_.broadcast(packet);
}

void AsioNetworkProtocol::broadcastInvTx(const std::vector<blockchain::Hash256>& tx_hashes) {
    manager_.broadcast(WirePacket::createInvTx(tx_hashes));
}

void AsioNetworkProtocol::sendBlock(const PeerInfo& peer, const core::SharedBlock& block) {
    if (!block) return;
    ByteVec payload;
    block->serialize(payload);
    auto packet = WirePacket(MessageType::kBlock, std::move(payload));
    manager_.sendTo(peer.address + ":" + std::to_string(peer.port), packet);
}

auto AsioNetworkProtocol::connectedPeers() const -> std::vector<PeerInfo> {
    return manager_.getConnectedPeers();
}

auto AsioNetworkProtocol::peerCount() const noexcept -> std::size_t {
    return manager_.getConnectedPeers().size();
}

void AsioNetworkProtocol::disconnectPeer(const PeerInfo& peer, std::string_view reason) {
    LOG_INFO("Disconnecting peer " + peer.address + ":" + std::to_string(peer.port) + " - " + std::string(reason));
    manager_.removePeer(peer.address + ":" + std::to_string(peer.port));
}

void AsioNetworkProtocol::banPeer(const PeerInfo& peer, std::string_view reason, std::uint32_t /*duration_seconds*/) {
    LOG_INFO("Banning peer " + peer.address + ":" + std::to_string(peer.port) + " - " + std::string(reason));
    manager_.banAddress(peer.address); // ban by IP address
}

void AsioNetworkProtocol::requestHeaders(const PeerInfo& peer, const Hash256& /*from_hash*/, BlockHeight /*count*/) {
    // Stub
    (void)peer;
}

void AsioNetworkProtocol::requestBlockData(const PeerInfo& peer, const Hash256& /*block_hash*/) {
    // Stub
    (void)peer;
}

void AsioNetworkProtocol::onBlockReceived(BlockReceivedCallback callback) {
    dispatcher_.setBlockCallback(std::move(callback));
}

void AsioNetworkProtocol::onTransactionReceived(TxReceivedCallback callback) {
    dispatcher_.setTxCallback(std::move(callback));
}

void AsioNetworkProtocol::onPeerConnected(PeerConnectedCallback /*callback*/) {
    // Not explicitly hooked up yet
}

void AsioNetworkProtocol::onPeerDisconnected(PeerDisconnectedCallback /*callback*/) {
    // Not explicitly hooked up yet
}

}  // namespace blockchain::net
