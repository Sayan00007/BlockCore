// ==============================================================================
// BlockCore — AsioNetworkProtocol Implementation
// ==============================================================================

#include "blockcore/net/AsioNetworkProtocol.hpp"
#include "blockcore/util/Logger.hpp"

namespace blockchain::net {

AsioNetworkProtocol::AsioNetworkProtocol(core::Chain& chain, core::Mempool& mempool, util::ThreadPool& workers)
    : workers_(workers),
      sync_manager_(chain),
      dispatcher_(chain, mempool, sync_manager_),
      server_(ioc_, manager_, dispatcher_),
      client_(ioc_, manager_, dispatcher_, [&chain]() { return chain.height(); })
{}

AsioNetworkProtocol::~AsioNetworkProtocol() {
    stop();
}

auto AsioNetworkProtocol::start(std::uint16_t listen_port, std::span<const std::string> seed_nodes) -> VoidResult {
    if (is_running_.exchange(true)) {
        return makeError(ErrorCode::kUnknown, "Network protocol already running");
    }

    server_.start(listen_port);

    for (const auto& seed : seed_nodes) {
        auto pos = seed.find(':');
        if (pos != std::string::npos) {
            std::string host = seed.substr(0, pos);
            std::uint16_t port = static_cast<std::uint16_t>(std::stoi(seed.substr(pos + 1)));
            client_.connect(host, port);
        } else {
            client_.connect(seed, kDefaultP2PPort);
        }
    }

    // Run the io_context on the thread pool
    for (std::size_t i = 0; i < workers_.workerCount(); ++i) {
        workers_.submit([this]() {
            ioc_.run();
        });
    }

    return {};
}

void AsioNetworkProtocol::stop() {
    if (is_running_.exchange(false)) {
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
    // Ban logic not fully implemented, just disconnecting for now
    disconnectPeer(peer, reason);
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
