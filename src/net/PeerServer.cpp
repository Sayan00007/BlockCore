// ==============================================================================
// BlockCore — PeerServer Implementation
// ==============================================================================

#include "blockcore/net/PeerServer.hpp"
#include "blockcore/util/Logger.hpp"

#include <utility>

namespace blockchain::net {

PeerServer::PeerServer(asio::io_context& ioc, PeerManager& manager, MessageDispatcher& dispatcher)
    : ioc_(ioc), acceptor_(ioc), manager_(manager), dispatcher_(dispatcher)
{}

void PeerServer::start(std::uint16_t port) {
    asio::ip::tcp::endpoint endpoint(asio::ip::tcp::v4(), port);
    
    std::error_code ec;
    acceptor_.open(endpoint.protocol(), ec);
    if (ec) {
        LOG_ERROR("Failed to open acceptor on port " + std::to_string(port) + ": " + ec.message());
        return;
    }
    
    acceptor_.set_option(asio::ip::tcp::acceptor::reuse_address(true), ec);
    acceptor_.bind(endpoint, ec);
    if (ec) {
        LOG_ERROR("Failed to bind acceptor to port " + std::to_string(port) + ": " + ec.message());
        return;
    }
    
    acceptor_.listen(asio::socket_base::max_listen_connections, ec);
    if (ec) {
        LOG_ERROR("Failed to listen on port " + std::to_string(port) + ": " + ec.message());
        return;
    }

    LOG_INFO("PeerServer listening on port " + std::to_string(port));
    doAccept();
}

void PeerServer::stop() {
    if (acceptor_.is_open()) {
        std::error_code ec;
        acceptor_.close(ec);
    }
}

void PeerServer::doAccept() {
    acceptor_.async_accept(
        [this](std::error_code ec, asio::ip::tcp::socket socket) {
            if (!ec) {
                auto ip = socket.remote_endpoint().address().to_string();
                if (manager_.isBanned(ip)) {
                    LOG_WARN("Rejected connection from banned IP: " + ip);
                    std::error_code close_ec;
                    socket.close(close_ec);
                } else if (manager_.isFull()) {
                    LOG_WARN("Max peers reached (" + std::to_string(PeerManager::kMaxPeers) + "), rejecting connection from " + ip);
                    std::error_code close_ec;
                    socket.close(close_ec);
                } else {
                    auto session = std::make_shared<PeerSession>(std::move(socket), true);
                    manager_.addPeer(session);

                    session->start(
                        [this](std::shared_ptr<PeerSession> s, WirePacket packet) {
                            dispatcher_.dispatch(s, std::move(packet));
                        },
                        [this](std::shared_ptr<PeerSession> s, std::error_code error) {
                            if (error != asio::error::eof && error != asio::error::connection_reset) {
                                LOG_WARN("Peer error " + s->endpointStr() + ": " + error.message());
                            }
                            manager_.removePeer(s->endpointStr());
                        }
                    );
                }
            } else if (ec != asio::error::operation_aborted) {
                LOG_ERROR("Accept failed: " + ec.message());
            }

            if (acceptor_.is_open()) {
                doAccept();
            }
        });
}

}  // namespace blockchain::net
