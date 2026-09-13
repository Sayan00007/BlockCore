#pragma once

// ==============================================================================
// BlockCore — AsioNetworkProtocol
// ==============================================================================
//
// Facade implementing the INetworkProtocol interface.
// Wraps Boost.Asio io_context, PeerServer, PeerClient, PeerManager, and MessageDispatcher.
//
// ==============================================================================

#include "blockcore/net/INetworkProtocol.hpp"
#include "blockcore/net/PeerManager.hpp"
#include "blockcore/net/PeerServer.hpp"
#include "blockcore/net/BlockSyncManager.hpp"
#include "blockcore/net/MessageDispatcher.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/util/ThreadPool.hpp"

#include <asio.hpp>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace blockchain::net {

class AsioNetworkProtocol : public INetworkProtocol {
public:
    AsioNetworkProtocol(core::Chain& chain, core::Mempool& mempool, util::ThreadPool& workers);
    ~AsioNetworkProtocol() override;

    // Non-copyable, non-movable
    AsioNetworkProtocol(const AsioNetworkProtocol&) = delete;
    AsioNetworkProtocol& operator=(const AsioNetworkProtocol&) = delete;
    AsioNetworkProtocol(AsioNetworkProtocol&&) = delete;
    AsioNetworkProtocol& operator=(AsioNetworkProtocol&&) = delete;

    [[nodiscard]] auto start(std::uint16_t listen_port,
                             std::span<const std::string> seed_nodes) -> VoidResult override;
    void stop() override;
    [[nodiscard]] auto isRunning() const noexcept -> bool override;

    /// Attempt to connect to a new peer at runtime
    void connectToPeer(const std::string& host, std::uint16_t port);

    void broadcastBlock(const core::SharedBlock& block) override;
    void broadcastTransaction(const core::Transaction& tx) override;
    
    // Broadcast lightweight inventory instead of full tx
    void broadcastInvTx(const std::vector<blockchain::Hash256>& tx_hashes);

    void sendBlock(const PeerInfo& peer, const core::SharedBlock& block) override;

    [[nodiscard]] auto connectedPeers() const -> std::vector<PeerInfo> override;
    [[nodiscard]] auto peerCount() const noexcept -> std::size_t override;
    void disconnectPeer(const PeerInfo& peer, std::string_view reason) override;
    void banPeer(const PeerInfo& peer, std::string_view reason, std::uint32_t duration_seconds = 3600) override;

    void requestHeaders(const PeerInfo& peer, const Hash256& from_hash, BlockHeight count) override;
    void requestBlockData(const PeerInfo& peer, const Hash256& block_hash) override;

    void onBlockReceived(BlockReceivedCallback callback) override;
    void onTransactionReceived(TxReceivedCallback callback) override;
    void onPeerConnected(PeerConnectedCallback callback) override;
    void onPeerDisconnected(PeerDisconnectedCallback callback) override;

private:
    void startPingTimer();

    std::atomic<bool> is_running_{false};

    asio::io_context ioc_;
    asio::steady_timer ping_timer_;
    util::ThreadPool& workers_;
    
    PeerManager manager_;
    BlockSyncManager sync_manager_;
    MessageDispatcher dispatcher_;
    PeerServer server_;
    PeerClient client_;
};

}  // namespace blockchain::net
