#pragma once

// ==============================================================================
// BlockCore — MessageDispatcher
// ==============================================================================
//
// Routes incoming WirePackets to the appropriate processing logic.
// Interfaces with Chain (for blocks) and Mempool (for transactions).
//
// ==============================================================================

#include "blockcore/net/WireProtocol.hpp"
#include "blockcore/net/PeerSession.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/net/INetworkProtocol.hpp"

#include <memory>

namespace blockchain::net {

class BlockSyncManager;

class MessageDispatcher {
public:
    explicit MessageDispatcher(core::Chain& chain, core::Mempool& mempool, BlockSyncManager& sync_manager);
    ~MessageDispatcher() = default;

    // Non-copyable, non-movable
    MessageDispatcher(const MessageDispatcher&) = delete;
    MessageDispatcher& operator=(const MessageDispatcher&) = delete;
    MessageDispatcher(MessageDispatcher&&) = delete;
    MessageDispatcher& operator=(MessageDispatcher&&) = delete;

    /// Process an incoming packet from a specific peer session
    void dispatch(std::shared_ptr<PeerSession> session, WirePacket packet);

    // Event callbacks
    void setBlockCallback(BlockReceivedCallback cb);
    void setTxCallback(TxReceivedCallback cb);

private:
    void handleVersion(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handleVerAck(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handlePing(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handlePong(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handleBlock(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handleTx(std::shared_ptr<PeerSession> session, WirePacket& packet);
    
    // IBD specific handlers
    void handleGetBlocks(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handleInvBlock(std::shared_ptr<PeerSession> session, WirePacket& packet);
    void handleGetData(std::shared_ptr<PeerSession> session, WirePacket& packet);

    core::Chain& chain_;
    core::Mempool& mempool_;
    BlockSyncManager& sync_manager_;

    BlockReceivedCallback on_block_;
    TxReceivedCallback on_tx_;
};

}  // namespace blockchain::net
