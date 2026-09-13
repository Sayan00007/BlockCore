#pragma once

// ==============================================================================
// BlockCore — INetworkProtocol (Abstract P2P Network Interface)
// ==============================================================================
//
// Polymorphic interface for the P2P networking layer.
// Decouples the consensus engine from the transport implementation.
//
// Implementations:
//   - AsioNetworkProtocol (production: standalone Asio TCP)
//   - MockNetworkProtocol (testing: in-process simulated network)
//
// ==============================================================================

#include "blockcore/core/Block.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace blockchain::net {

// ==============================================================================
// Peer Information
// ==============================================================================

struct PeerInfo {
    std::string   address{};         ///< IP address or hostname
    std::uint16_t port{0};           ///< TCP port
    std::string   node_id{};         ///< Self-reported node identifier
    std::uint32_t protocol_version{};///< Peer's protocol version
    std::uint64_t best_height{0};    ///< Peer's reported chain height
    bool          is_inbound{false}; ///< true if the peer connected to us
};

// ==============================================================================
// Wire Protocol Message Types
// ==============================================================================

enum class MessageType : std::uint16_t {
    // --- Handshake ---
    kVersion    = 0x0001,    ///< Version exchange (initial handshake)
    kVerAck     = 0x0002,    ///< Version acknowledgement

    // --- Heartbeat ---
    kPing       = 0x0010,    ///< Ping (keepalive)
    kPong       = 0x0011,    ///< Pong (keepalive response)

    // --- Block Propagation ---
    kBlock      = 0x0020,    ///< Full block
    kBlockHeader = 0x0021,   ///< Single block header (deprecated, use kHeaders)
    kGetBlocks  = 0x0022,    ///< Request block hashes (by height range)
    kGetData    = 0x0023,    ///< Request full block data (by hash)
    kInvBlock   = 0x0024,    ///< Inventory: announce new block hash
    kGetHeaders = 0x0025,    ///< Request a batch of headers (by hash locator)
    kHeaders    = 0x0026,    ///< A batch of block headers (response to kGetHeaders)

    // --- Transaction Propagation ---
    kTx         = 0x0030,    ///< Full transaction
    kInvTx      = 0x0031,    ///< Inventory: announce new transaction hash
    kGetTx      = 0x0032,    ///< Request full transaction data (by hash)

    // --- Peer Discovery ---
    kGetAddr    = 0x0040,    ///< Request peer addresses
    kAddr       = 0x0041,    ///< List of peer addresses

    // --- Status ---
    kReject     = 0x00F0,    ///< Rejection notice
};

// ==============================================================================
// Network Event Callbacks
// ==============================================================================

/// Called when a new block is received from a peer
using BlockReceivedCallback = std::function<void(std::unique_ptr<blockchain::core::Block> block,
                                                  const PeerInfo& from_peer)>;

/// Called when a new transaction is received from a peer
using TxReceivedCallback = std::function<void(blockchain::core::Transaction tx,
                                               const PeerInfo& from_peer)>;

/// Called when a peer connects
using PeerConnectedCallback = std::function<void(const PeerInfo& peer)>;

/// Called when a peer disconnects
using PeerDisconnectedCallback = std::function<void(const PeerInfo& peer, std::string_view reason)>;

// ==============================================================================
// INetworkProtocol — Abstract Base
// ==============================================================================

class INetworkProtocol {
public:
    virtual ~INetworkProtocol() = default;

    // Non-copyable, non-movable
    INetworkProtocol(const INetworkProtocol&) = delete;
    INetworkProtocol& operator=(const INetworkProtocol&) = delete;
    INetworkProtocol(INetworkProtocol&&) = delete;
    INetworkProtocol& operator=(INetworkProtocol&&) = delete;

    // =========================================================================
    // Lifecycle
    // =========================================================================

    /// Start the network layer (begin accepting connections and connecting to seeds)
    /// @param listen_port   Port to listen for inbound connections
    /// @param seed_nodes    List of seed node addresses ("host:port")
    [[nodiscard]] virtual auto start(std::uint16_t listen_port,
                                      std::span<const std::string> seed_nodes) -> VoidResult = 0;

    /// Stop the network layer (close all connections, stop I/O threads)
    virtual void stop() = 0;

    /// Check if the network layer is running
    [[nodiscard]] virtual auto isRunning() const noexcept -> bool = 0;

    // =========================================================================
    // Broadcasting (outbound)
    // =========================================================================

    /// Broadcast a block to all connected peers
    virtual void broadcastBlock(const blockchain::core::SharedBlock& block) = 0;

    /// Broadcast a transaction to all connected peers
    virtual void broadcastTransaction(const blockchain::core::Transaction& tx) = 0;

    virtual void broadcastInvTx(const std::vector<blockchain::Hash256>& tx_hashes) = 0;

    /// Send a block to a specific peer
    virtual void sendBlock(const PeerInfo& peer,
                           const blockchain::core::SharedBlock& block) = 0;

    // =========================================================================
    // Peer Management
    // =========================================================================

    /// Get the list of currently connected peers
    [[nodiscard]] virtual auto connectedPeers() const -> std::vector<PeerInfo> = 0;

    /// Get the number of connected peers
    [[nodiscard]] virtual auto peerCount() const noexcept -> std::size_t = 0;

    /// Disconnect a specific peer
    virtual void disconnectPeer(const PeerInfo& peer, std::string_view reason) = 0;

    /// Ban a peer (prevent reconnection for a duration)
    virtual void banPeer(const PeerInfo& peer, std::string_view reason,
                         std::uint32_t duration_seconds = 3600) = 0;

    // =========================================================================
    // Block Synchronization
    // =========================================================================

    /// Request block headers from a peer (headers-first sync)
    virtual void requestHeaders(const PeerInfo& peer,
                                const blockchain::Hash256& from_hash,
                                blockchain::BlockHeight count) = 0;

    /// Request full block data from a peer by hash
    virtual void requestBlockData(const PeerInfo& peer,
                                   const blockchain::Hash256& block_hash) = 0;

    // =========================================================================
    // Event Subscriptions
    // =========================================================================

    virtual void onBlockReceived(BlockReceivedCallback callback) = 0;
    virtual void onTransactionReceived(TxReceivedCallback callback) = 0;
    virtual void onPeerConnected(PeerConnectedCallback callback) = 0;
    virtual void onPeerDisconnected(PeerDisconnectedCallback callback) = 0;

protected:
    INetworkProtocol() = default;
};

}  // namespace blockchain::net
