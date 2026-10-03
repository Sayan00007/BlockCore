// ==============================================================================
// BlockCore — BlockSyncManager Tests
// ==============================================================================

#include "blockcore/net/BlockSyncManager.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/net/MessageDispatcher.hpp"
#include "blockcore/net/PeerSession.hpp"
#include "blockcore/storage/MemoryStorage.hpp"
#include "blockcore/util/Logger.hpp"

#include <gtest/gtest.h>
#include <asio.hpp>
#include <memory>
#include <queue>

using namespace blockchain;
using namespace blockchain::net;
using namespace blockchain::core;

// Mock session to capture outgoing packets
class MockPeerSession : public PeerSession {
public:
    MockPeerSession(asio::ip::tcp::socket sock)
        : PeerSession(std::move(sock), true) {}

    void sendPacket(const WirePacket& packet) override {
        sent_packets.push(packet.serialize());
    }

    std::queue<ByteVec> sent_packets;
};

TEST(BlockSyncManager, StartsSync) {
    util::Logger::instance().initialize("logs", false, util::LogLevel::kTrace);
    
    std::cout << "1. Setup storage" << std::endl;
    // Setup in-memory chain
    auto storage = std::make_shared<MemoryStorage>();
    EXPECT_TRUE(storage->open("").has_value());
    
    std::cout << "2. Init chain" << std::endl;
    Chain chain;
    EXPECT_TRUE(chain.initialize(storage).has_value());

    asio::io_context ioc;
    
    std::cout << "3. Init SyncManager" << std::endl;
    BlockSyncManager sync_manager(chain);

    std::cout << "4. Setup Peer" << std::endl;
    asio::ip::tcp::socket sock(ioc);
    auto peer = std::make_shared<MockPeerSession>(std::move(sock));
    peer->info().best_height = 100;

    std::cout << "5. Start Sync" << std::endl;
    // Start sync
    sync_manager.startSync(peer, peer->info().best_height);
    
    std::cout << "6. Check syncing" << std::endl;
    EXPECT_TRUE(sync_manager.isSyncing());

    std::cout << "7. Check packets" << std::endl;
    // It should have sent a kGetHeaders message
    EXPECT_EQ(peer->sent_packets.size(), 1);
    
    if (peer->sent_packets.size() > 0) {
        auto packet_data = peer->sent_packets.front();
        peer->sent_packets.pop();

        auto deserialized = WirePacket::deserialize(packet_data);
        EXPECT_TRUE(deserialized.has_value());
        if (deserialized.has_value()) {
            auto packet = std::move(deserialized.value().first);
            EXPECT_EQ(packet.messageType(), MessageType::kGetHeaders);
        }
    }
}
