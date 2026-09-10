#pragma once

// ==============================================================================
// BlockCore — PeerSession
// ==============================================================================
//
// Represents a single TCP connection to a peer node.
// Handles asynchronous reading/writing of WirePackets.
// Follows the proactor pattern (Boost.Asio) using strands for thread safety.
//
// ==============================================================================

#include "blockcore/net/WireProtocol.hpp"
#include "blockcore/net/INetworkProtocol.hpp"
#include "blockcore/util/Logger.hpp"

#include <asio.hpp>
#include <deque>
#include <functional>
#include <memory>
#include <string>

namespace blockchain::net {

class PeerSession : public std::enable_shared_from_this<PeerSession> {
public:
    using PacketHandler = std::function<void(std::shared_ptr<PeerSession>, WirePacket)>;
    using ErrorHandler  = std::function<void(std::shared_ptr<PeerSession>, std::error_code)>;

    /// Construct a session with an established socket
    explicit PeerSession(asio::ip::tcp::socket socket, bool is_inbound);
    virtual ~PeerSession();

    // Non-copyable, non-movable
    PeerSession(const PeerSession&) = delete;
    PeerSession& operator=(const PeerSession&) = delete;
    PeerSession(PeerSession&&) = delete;
    PeerSession& operator=(PeerSession&&) = delete;

    /// Start asynchronous reading
    void start(PacketHandler on_packet, ErrorHandler on_error);

    /// Gracefully close the socket
    void close();

    /// Queue a packet for asynchronous sending
    virtual void sendPacket(const WirePacket& packet);

    /// Disconnect peer (forceful drop)
    void drop();

    /// Accessors
    [[nodiscard]] auto info() const -> const PeerInfo& { return info_; }
    auto info() -> PeerInfo& { return info_; }
    
    [[nodiscard]] auto endpointStr() const -> std::string;

private:
    void doReadHeader();
    void doReadPayload(std::size_t payload_length);
    void doWrite();

    asio::ip::tcp::socket socket_;
    asio::strand<asio::any_io_executor> strand_;

    bool is_inbound_;
    PeerInfo info_;

    // Callbacks
    PacketHandler on_packet_;
    ErrorHandler on_error_;

    // Read state
    ByteVec read_buffer_;

    // Write state
    std::deque<ByteVec> write_queue_;
};

}  // namespace blockchain::net
