// ==============================================================================
// BlockCore — PeerClient Implementation
// ==============================================================================

#include "blockcore/net/PeerServer.hpp"  // Includes both Server and Client in our header structure
#include "blockcore/util/Logger.hpp"

#include <utility>

namespace blockchain::net {

PeerClient::PeerClient(asio::io_context& ioc, PeerManager& manager, MessageDispatcher& dispatcher, HeightProvider height_provider)
    : ioc_(ioc), resolver_(ioc), manager_(manager), dispatcher_(dispatcher), height_provider_(std::move(height_provider)) {
}

void PeerClient::connect(const std::string& host, std::uint16_t port) {
    if (manager_.isBanned(host)) {
        LOG_INFO("Skipping connection to banned peer: " + host);
        return;
    }

    auto port_str = std::to_string(port);
    LOG_INFO("Resolving seed node: " + host + ":" + port_str);

    resolver_.async_resolve(host, port_str,
        [this, host, port_str](std::error_code ec, asio::ip::tcp::resolver::results_type results) {
            if (ec) {
                LOG_ERROR("Failed to resolve " + host + ":" + port_str + " - " + ec.message());
                return;
            }

            auto socket = std::make_shared<asio::ip::tcp::socket>(ioc_);

            asio::async_connect(*socket, results,
                [this, socket, host, port_str](std::error_code connect_ec, const asio::ip::tcp::endpoint& endpoint) {
                    if (connect_ec) {
                        LOG_ERROR("Failed to connect to " + host + ":" + port_str + " - " + connect_ec.message());
                        return;
                    }

                    LOG_INFO("Connected to seed node at " + endpoint.address().to_string() + ":" + std::to_string(endpoint.port()));

                    auto session = std::make_shared<PeerSession>(std::move(*socket), false);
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

                    // Initiate handshake
                    std::uint64_t current_height = height_provider_ ? height_provider_() : 0;
                    session->sendPacket(WirePacket::createVersion(kProtocolVersion, current_height, "blockcore-node"));
                });
        });
}

}  // namespace blockchain::net
