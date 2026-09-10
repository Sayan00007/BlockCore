#pragma once

// ==============================================================================
// BlockCore — PeerServer & PeerClient
// ==============================================================================
//
// PeerServer: Listens for incoming connections and creates PeerSessions.
// PeerClient: Connects to outbound peers and creates PeerSessions.
//
// ==============================================================================

#include "blockcore/net/PeerSession.hpp"
#include "blockcore/net/PeerManager.hpp"
#include "blockcore/net/MessageDispatcher.hpp"

#include <asio.hpp>
#include <memory>
#include <string>

namespace blockchain::net {

class PeerServer {
public:
    PeerServer(asio::io_context& ioc, PeerManager& manager, MessageDispatcher& dispatcher);
    ~PeerServer() = default;

    // Non-copyable, non-movable
    PeerServer(const PeerServer&) = delete;
    PeerServer& operator=(const PeerServer&) = delete;
    PeerServer(PeerServer&&) = delete;
    PeerServer& operator=(PeerServer&&) = delete;

    void start(std::uint16_t port);
    void stop();

private:
    void doAccept();

    asio::io_context& ioc_;
    asio::ip::tcp::acceptor acceptor_;
    PeerManager& manager_;
    MessageDispatcher& dispatcher_;
};

class PeerClient {
public:
    using HeightProvider = std::function<std::uint64_t()>;

    PeerClient(asio::io_context& ioc, PeerManager& manager, MessageDispatcher& dispatcher, HeightProvider height_provider);
    ~PeerClient() = default;

    // Non-copyable, non-movable
    PeerClient(const PeerClient&) = delete;
    PeerClient& operator=(const PeerClient&) = delete;
    PeerClient(PeerClient&&) = delete;
    PeerClient& operator=(PeerClient&&) = delete;

    void connect(const std::string& host, std::uint16_t port);

private:
    asio::io_context& ioc_;
    asio::ip::tcp::resolver resolver_;
    PeerManager& manager_;
    MessageDispatcher& dispatcher_;
    HeightProvider height_provider_;
};

}  // namespace blockchain::net
