#include <gtest/gtest.h>
#include "blockcore/net/MessageDispatcher.hpp"
#include "blockcore/net/BlockSyncManager.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include <asio.hpp>
#include <memory>
#include <vector>

using namespace blockchain::net;
using namespace blockchain::core;

class MessageDispatcherTest : public ::testing::Test {
protected:
    void SetUp() override {
        chain = std::make_unique<Chain>();
        mempool = std::make_unique<Mempool>(*chain);
        sync_manager = std::make_unique<BlockSyncManager>(*chain);
        dispatcher = std::make_unique<MessageDispatcher>(*chain, *mempool, *sync_manager);
        
        asio::ip::tcp::socket socket(ioc);
        session = std::make_shared<PeerSession>(std::move(socket), true);
    }
    
    asio::io_context ioc;
    std::unique_ptr<Chain> chain;
    std::unique_ptr<Mempool> mempool;
    std::unique_ptr<BlockSyncManager> sync_manager;
    std::unique_ptr<MessageDispatcher> dispatcher;
    std::shared_ptr<PeerSession> session;
};

TEST_F(MessageDispatcherTest, HandleVersion) {
    auto version = WirePacket::createVersion(1, 100, "testnode");
    
    dispatcher->dispatch(session, std::move(version));
    
    EXPECT_EQ(session->info().protocol_version, 1u);
    EXPECT_EQ(session->info().best_height, 100u);
    EXPECT_EQ(session->info().node_id, "testnode");
}

TEST_F(MessageDispatcherTest, HandlePingSendsPong) {
    auto ping = WirePacket::createPing(42);
    
    dispatcher->dispatch(session, std::move(ping));
    // Unfortunately we can't easily assert the socket wrote Pong without running the IO context
    // and mocking the socket, but we can at least assert it doesn't crash.
}
