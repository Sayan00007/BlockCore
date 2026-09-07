#include <gtest/gtest.h>
#include "blockcore/net/PeerManager.hpp"
#include <asio.hpp>

using namespace blockchain::net;

TEST(PeerManagerTest, AddAndRemovePeer) {
    PeerManager manager;
    
    asio::io_context ioc;
    asio::ip::tcp::socket socket(ioc);
    auto session = std::make_shared<PeerSession>(std::move(socket), true);
    
    // We cannot reliably predict endpointStr() if socket is unconnected, but it will be something like ":0"
    std::string endpoint = session->endpointStr();
    
    manager.addPeer(session);
    auto peers = manager.getConnectedPeers();
    EXPECT_EQ(peers.size(), 1u);
    
    manager.removePeer(endpoint);
    peers = manager.getConnectedPeers();
    EXPECT_EQ(peers.size(), 0u);
}

TEST(PeerManagerTest, CloseAll) {
    PeerManager manager;
    
    asio::io_context ioc;
    asio::ip::tcp::socket socket1(ioc);
    auto session1 = std::make_shared<PeerSession>(std::move(socket1), true);
    manager.addPeer(session1);
    
    manager.closeAll();
    auto peers = manager.getConnectedPeers();
    EXPECT_EQ(peers.size(), 0u);
}
