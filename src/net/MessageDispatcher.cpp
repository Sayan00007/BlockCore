// ==============================================================================
// BlockCore — MessageDispatcher Implementation
// ==============================================================================

#include "blockcore/net/MessageDispatcher.hpp"
#include "blockcore/util/Logger.hpp"

#include "blockcore/net/BlockSyncManager.hpp"
#include <utility>

namespace blockchain::net {

MessageDispatcher::MessageDispatcher(core::Chain& chain, core::Mempool& mempool, BlockSyncManager& sync_manager)
    : chain_(chain), mempool_(mempool), sync_manager_(sync_manager)
{}

void MessageDispatcher::setBlockCallback(BlockReceivedCallback cb) {
    on_block_ = std::move(cb);
}

void MessageDispatcher::setTxCallback(TxReceivedCallback cb) {
    on_tx_ = std::move(cb);
}

void MessageDispatcher::setDiscoveryCallbacks(GetAddressesCallback get_addrs, ConnectPeerCallback connect_peer, AddKnownAddressCallback add_known_addr) {
    get_addrs_ = std::move(get_addrs);
    connect_peer_ = std::move(connect_peer);
    add_known_addr_ = std::move(add_known_addr);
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
        case MessageType::kInvTx:
            handleInvTx(session, packet);
            break;
        case MessageType::kGetTx:
            handleGetTx(session, packet);
            break;
        case MessageType::kGetBlocks:
            handleGetBlocks(session, packet);
            break;
        case MessageType::kInvBlock:
            handleInvBlock(session, packet);
            break;
        case MessageType::kGetData:
            handleGetData(session, packet);
            break;
        case MessageType::kGetHeaders:
            handleGetHeaders(session, packet);
            break;
        case MessageType::kHeaders:
            handleHeaders(session, packet);
            break;
        case MessageType::kGetAddr:
            handleGetAddr(session, packet);
            break;
        case MessageType::kAddr:
            handleAddr(session, packet);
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

    // If inbound, we need to send our Version as well
    if (session->info().is_inbound) {
        session->sendPacket(WirePacket::createVersion(kProtocolVersion, chain_.height(), "blockcore-node"));
    }

    // Trigger IBD if the peer is ahead
    sync_manager_.startSync(session, best_height);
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
    
    // If we are syncing, pass the block to BlockSyncManager
    if (sync_manager_.isSyncing()) {
        sync_manager_.onBlockData(session, std::move(block));
    } else {
        // Normal operation
        if (on_block_) {
            on_block_(std::move(block), session->info());
        }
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

void MessageDispatcher::handleInvTx(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 2) return; // Need at least count

    std::uint16_t count = 0;
    for (std::size_t i = 0; i < 2; ++i) {
        count = static_cast<std::uint16_t>(count | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8)));
    }

    if (payload.size() < static_cast<std::size_t>(2 + count * 32)) return;

    for (std::size_t i = 0; i < count; ++i) {
        Hash256 hash;
        std::memcpy(hash.data(), payload.data() + 2 + (i * 32), 32);

        if (!mempool_.contains(hash)) {
            // Request the full transaction since we don't have it
            session->sendPacket(WirePacket::createGetTx(hash));
        }
    }
}

void MessageDispatcher::handleGetTx(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 32) return;

    Hash256 hash;
    std::memcpy(hash.data(), payload.data(), 32);

    auto tx_opt = mempool_.getTransaction(hash);
    if (tx_opt) {
        // We have it, so send the full tx back
        ByteVec tx_payload;
        tx_opt->serialize(tx_payload);
        session->sendPacket(WirePacket(MessageType::kTx, std::move(tx_payload)));
    }
}

void MessageDispatcher::handleGetBlocks(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 10) return; // 8 bytes height, 2 bytes count

    BlockHeight start_height = 0;
    std::uint16_t count = 0;

    for (std::size_t i = 0; i < 8; ++i) {
        start_height |= static_cast<std::uint64_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8);
    }
    for (std::size_t i = 0; i < 2; ++i) {
        count = static_cast<std::uint16_t>(count | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[8 + i])) << (i * 8)));
    }

    std::vector<Hash256> hashes;
    for (std::uint16_t i = 0; i < count; ++i) {
        auto hash = chain_.getHashByHeight(start_height + i);
        if (hash) {
            hashes.push_back(*hash);
        } else {
            break; // End of chain
        }
    }

    if (!hashes.empty()) {
        session->sendPacket(WirePacket::createInvBlock(hashes));
    }
}

void MessageDispatcher::handleInvBlock(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 2) return;

    std::uint16_t count = 0;
    for (std::size_t i = 0; i < 2; ++i) {
        count = static_cast<std::uint16_t>(count | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8)));
    }

    if (payload.size() < static_cast<std::size_t>(2 + (count * 32))) return;

    std::vector<Hash256> hashes;
    for (std::uint16_t i = 0; i < count; ++i) {
        Hash256 hash;
        std::memcpy(hash.data(), payload.data() + 2 + (i * 32), 32);
        hashes.push_back(hash);
    }

    sync_manager_.onInvBlock(session, hashes);
}

void MessageDispatcher::handleGetData(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 32) return;

    Hash256 hash;
    std::memcpy(hash.data(), payload.data(), 32);

    auto block = chain_.getBlockByHash(hash);
    if (block) {
        ByteVec serialized_block;
        (*block)->serialize(serialized_block);
        session->sendPacket(WirePacket(MessageType::kBlock, std::move(serialized_block)));
    }
}

void MessageDispatcher::handleGetAddr(std::shared_ptr<PeerSession> session, WirePacket& /*packet*/) {
    if (get_addrs_) {
        auto addrs = get_addrs_();
        if (!addrs.empty()) {
            session->sendPacket(WirePacket::createAddr(addrs));
        }
    }
}

void MessageDispatcher::handleAddr(std::shared_ptr<PeerSession> /*session*/, WirePacket& packet) {
    if (!connect_peer_) return;

    auto payload = packet.payload();
    if (payload.size() < 2) return;

    std::uint16_t count = 0;
    for (std::size_t i = 0; i < 2; ++i) {
        count = static_cast<std::uint16_t>(count | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8)));
    }

    std::size_t offset = 2;
    for (std::uint16_t i = 0; i < count; ++i) {
        if (offset >= payload.size()) break;
        
        std::size_t len = static_cast<std::size_t>(static_cast<std::uint8_t>(payload[offset++]));
        if (offset + len > payload.size()) break;

        std::string addr_str;
        for (std::size_t j = 0; j < len; ++j) {
            addr_str.push_back(static_cast<char>(payload[offset++]));
        }

        // Parse host:port
        auto colon_pos = addr_str.find_last_of(':');
        if (colon_pos != std::string::npos && colon_pos + 1 < addr_str.length()) {
            std::string host = addr_str.substr(0, colon_pos);
            try {
                std::uint16_t port = static_cast<std::uint16_t>(std::stoul(addr_str.substr(colon_pos + 1)));
                if (add_known_addr_) {
                    add_known_addr_(addr_str);
                }
                // Attempt to connect (PeerClient handles duplicate checks implicitly if we try to connect to an existing session, or we can just rely on the connection failing/aborting if already connected)
                // We'll let AsioNetworkProtocol handle duplicate checks.
                connect_peer_(host, port);
            } catch (...) {
                // Invalid port number, ignore
            }
        }
    }
}

void MessageDispatcher::handleGetHeaders(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 2) return;
    
    // We parse the locator hashes
    std::uint16_t num_locators = 0;
    for (std::size_t i = 0; i < 2; ++i) {
        num_locators = static_cast<std::uint16_t>(num_locators | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8)));
    }
    
    // Simplification for Phase 21: Just send back up to 2000 headers starting from the block
    // *after* the first locator hash we find in our chain. If no locator is found, start from Genesis + 1.
    // Full stop_hash logic is omitted for simplicity in this iteration.
    
    std::vector<core::BlockHeader> headers_to_send;
    BlockHeight start_height = 0;
    
    std::size_t offset = 2;
    for (std::size_t i = 0; i < num_locators && offset + 32 <= payload.size(); ++i) {
        Hash256 hash;
        std::memcpy(hash.data(), payload.data() + offset, 32);
        offset += 32;
        
        auto index = chain_.blockTree().getIndex(hash);
        if (index) {
            start_height = index->height() + 1;
            break;
        }
    }
    
    // Collect headers up to kBatchSize
    auto best_height = chain_.height();
    for (BlockHeight h = start_height; h <= best_height && headers_to_send.size() < BlockSyncManager::kBatchSize; ++h) {
        if (auto header = chain_.getHeaderByHeight(h)) {
            headers_to_send.push_back(*header);
        }
    }
    
    if (!headers_to_send.empty()) {
        ByteVec serialized;
        // Count (2 bytes)
        auto count_val = static_cast<std::uint16_t>(headers_to_send.size());
        serialized.push_back(static_cast<std::byte>(count_val & 0xFF));
        serialized.push_back(static_cast<std::byte>((count_val >> 8) & 0xFF));
        for (const auto& hdr : headers_to_send) {
            hdr.serialize(serialized);
        }
        session->sendPacket(WirePacket::createHeaders(std::move(serialized)));
    }
}

void MessageDispatcher::handleHeaders(std::shared_ptr<PeerSession> session, WirePacket& packet) {
    auto payload = packet.payload();
    if (payload.size() < 2) return;
    
    std::uint16_t count = 0;
    for (std::size_t i = 0; i < 2; ++i) {
        count = static_cast<std::uint16_t>(count | (static_cast<std::uint16_t>(static_cast<std::uint8_t>(payload[i])) << (i * 8)));
    }
    
    std::vector<core::BlockHeader> headers;
    headers.reserve(count);
    
    auto span = payload.subspan(2);
    for (std::uint16_t i = 0; i < count; ++i) {
        auto res = core::BlockHeader::deserialize(span);
        if (!res) {
            LOG_WARN("Failed to deserialize header from " + session->endpointStr());
            break;
        }
        headers.push_back(res.value().first);
        span = span.subspan(res.value().second);
    }
    
    sync_manager_.onHeaders(session, headers);
}

}  // namespace blockchain::net
