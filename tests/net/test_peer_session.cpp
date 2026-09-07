#include <gtest/gtest.h>
#include "blockcore/net/PeerSession.hpp"
#include <asio.hpp>
#include <thread>
#include <chrono>

using namespace blockchain::net;

TEST(PeerSessionTest, Lifecycle) {
    asio::io_context ioc;
    asio::ip::tcp::socket socket(ioc);
    
    // We cannot easily test async read/write without an established connection,
    // but we can test that the session initializes and closes correctly.
    auto session = std::make_shared<PeerSession>(std::move(socket), true);
    
    EXPECT_EQ(session->info().is_inbound, true);
    
    // Close should post to strand, so we run ioc
    session->close();
    ioc.poll();
}

TEST(PeerSessionTest, SendPacketWithoutConnectionDoesNotCrash) {
    asio::io_context ioc;
    asio::ip::tcp::socket socket(ioc);
    
    auto session = std::make_shared<PeerSession>(std::move(socket), false);
    
    auto ping = WirePacket::createPing(1234);
    session->sendPacket(ping);
    
    // Running the IO context will trigger doWrite, which will fail because socket isn't connected,
    // but it should not crash.
    ioc.poll();
}
