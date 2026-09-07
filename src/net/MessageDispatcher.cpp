// ==============================================================================
// BlockCore — MessageDispatcher Implementation
// ==============================================================================

#include "blockcore/net/MessageDispatcher.hpp"
#include "blockcore/util/Logger.hpp"

#include <utility>

namespace blockchain::net {

MessageDispatcher::MessageDispatcher(core::Chain& chain, core::Mempool& mempool)
    : chain_(chain), mempool_(mempool)
{}

void MessageDispatcher::setBlockCallback(BlockReceivedCallback cb) {
    on_block_ = std::move(cb);
}

void MessageDispatcher::setTxCallback(TxReceivedCallback cb) {
    on_tx_ = std::move(cb);
}

void MessageDispatcher::dispatch(std::shared_ptr<PeerSession> session, WirePacket packet) {
    if (!session) return;

    switch (packet.messageType()) {
        case MessageType::kVersion:
            handleVersion(session, packet);
            break;
        case MessageType::kVerAck:
            handleVerAck(session, packet);
            break;
        case MessageType::kPing:
            handlePing(session, packet);
            break;
        case MessageType::kPong:
            handlePong(session, packet);
            break;
        case MessageType::kBlock:
            handleBlock(session, packet);
            break;
        case MessageType::kTx:
            handleTx(session, packet);
            break;
        default:
            LOG_DEBUG("Received unhandled message type: " + std::string(messageTypeName(packet.messageType())));
            break;
    }
}

void MessageDispatcher::handleVersion(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 12) { // 4 version + 8 height
        session->drop();
        return;
    }

    std::uint32_t version = 0;
    std::uint64_t best_height = 0;
    
    // Parse version (4 bytes LE)
    for (std::size_t i = 0; i < 4; ++i) {
        version |= static_cast<std::uint32_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8);
    }
    // Parse height (8 bytes LE)
    for (std::size_t i = 0; i < 8; ++i) {
        best_height |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[4 + i])) << (i * 8);
    }

    // Node ID (string)
    if (payload.size() > 12) {
        std::size_t len = static_cast<std::size_t>(static_cast<std::uint8_t>(payload[12]));
        if (payload.size() >= 13 + len) {
            std::string node_id;
            for (std::size_t i = 0; i < len; ++i) {
                node_id.push_back(static_cast<char>(payload[13 + i]));
            }
            session->info().node_id = node_id;
        }
    }

    session->info().protocol_version = version;
    session->info().best_height = best_height;

    LOG_INFO("Peer " + session->endpointStr() + " handshake (Version " + 
             std::to_string(version) + ", Height " + std::to_string(best_height) + ")");

    // Reply with VerAck
    session->sendPacket(WirePacket::createVerAck());
}

void MessageDispatcher::handleVerAck(std::shared_ptr<PeerSession> session, WirePacket& /*packet*/) {
    LOG_INFO("Peer " + session->endpointStr() + " acknowledged version.");
}

void MessageDispatcher::handlePing(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 8) return;

    std::uint64_t nonce = 0;
    for (std::size_t i = 0; i < 8; ++i) {
        nonce |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8);
    }

    session->sendPacket(WirePacket::createPong(nonce));
}

void MessageDispatcher::handlePong(std::shared_ptr<PeerSession> /*session*/, WirePacket& /*packet*/) {
    // Keep-alive successful
}

void MessageDispatcher::handleBlock(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    auto result = core::Block::deserialize(payload);
    
    if (!result) {
        LOG_WARN("Failed to parse block from " + session->endpointStr() + ": " + std::string(result.error().message()));
        return;
    }

    auto block = std::make_unique<core::Block>(std::move(result.value()));
    
    if (on_block_) {
        on_block_(std::move(block), session->info());
    }
}

void MessageDispatcher::handleTx(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    auto result = core::Transaction::deserialize(payload);
    
    if (!result) {
        LOG_WARN("Failed to parse transaction from " + session->endpointStr() + ": " + std::string(result.error().message()));
        return;
    }
    
    if (on_tx_) {
        on_tx_(std::move(result.value().first), session->info());
    }
}

}  // namespace blockchain::net
