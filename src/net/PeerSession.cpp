// ==============================================================================
// BlockCore — PeerSession Implementation
// ==============================================================================

#include "blockcore/net/PeerSession.hpp"

#include <iostream>
#include <utility>

namespace blockchain::net {

PeerSession::PeerSession(asio::ip::tcp::socket socket, bool is_inbound)
    : socket_(std::move(socket)),
      strand_(asio::make_strand(socket_.get_executor())),
      is_inbound_(is_inbound)
{
    info_.is_inbound = is_inbound_;
    try {
        auto remote = socket_.remote_endpoint();
        info_.address = remote.address().to_string();
        info_.port = remote.port();
    } catch (const std::exception& e) {
        LOG_WARN(std::string("Failed to get remote endpoint: ") + e.what());
    }
}

PeerSession::~PeerSession() {
    if (socket_.is_open()) {
        std::error_code ec;
        socket_.close(ec);
    }
}

void PeerSession::start(PacketHandler on_packet, ErrorHandler on_error) {
    on_packet_ = std::move(on_packet);
    on_error_  = std::move(on_error);
    
    // Start the read loop
    asio::post(strand_, [self = shared_from_this()]() {
        self->doReadHeader();
    });
}

void PeerSession::close() {
    asio::post(strand_, [self = shared_from_this()]() {
        if (self->socket_.is_open()) {
            std::error_code ec;
            self->socket_.shutdown(asio::ip::tcp::socket::shutdown_both, ec);
            self->socket_.close(ec);
        }
    });
}

void PeerSession::drop() {
    close();
}

void PeerSession::sendPacket(const WirePacket& packet) {
    auto serialized = packet.serialize();
    
    asio::post(strand_, [self = shared_from_this(), data = std::move(serialized)]() mutable {
        bool write_in_progress = !self->write_queue_.empty();
        self->write_queue_.push_back(std::move(data));
        
        if (!write_in_progress) {
            self->doWrite();
        }
    });
}

auto PeerSession::endpointStr() const -> std::string {
    return info_.address + ":" + std::to_string(info_.port);
}

void PeerSession::doReadHeader() {
    read_buffer_.resize(WireHeader::kSize);

    asio::async_read(socket_,
        asio::buffer(read_buffer_.data(), WireHeader::kSize),
        asio::bind_executor(strand_,
            [self = shared_from_this()](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    if (self->on_error_) self->on_error_(self, ec);
                    return;
                }

                auto header_res = WireHeader::deserialize(ByteSpan{self->read_buffer_.data(), self->read_buffer_.size()});
                if (!header_res) {
                    LOG_WARN("Invalid wire header received from " + self->endpointStr());
                    if (self->on_error_) self->on_error_(self, asio::error::make_error_code(asio::error::operation_aborted));
                    return;
                }

                auto header = *header_res;
                if (!header.validateMagic()) {
                    LOG_WARN("Invalid magic bytes from " + self->endpointStr());
                    if (self->on_error_) self->on_error_(self, asio::error::make_error_code(asio::error::operation_aborted));
                    return;
                }

                if (header.payload_length > kMaxPayloadSize) {
                    LOG_WARN("Payload too large from " + self->endpointStr());
                    if (self->on_error_) self->on_error_(self, asio::error::make_error_code(asio::error::operation_aborted));
                    return;
                }

                if (header.payload_length == 0) {
                    // Packet with no payload
                    if (self->on_packet_) {
                        WirePacket packet(header.msg_type, ByteVec{});
                        self->on_packet_(self, std::move(packet));
                    }
                    self->doReadHeader(); // Next packet
                } else {
                    self->doReadPayload(header.payload_length);
                }
            }
        )
    );
}

void PeerSession::doReadPayload(std::size_t payload_length) {
    auto current_size = read_buffer_.size();
    read_buffer_.resize(current_size + payload_length);

    asio::async_read(socket_,
        asio::buffer(read_buffer_.data() + current_size, payload_length),
        asio::bind_executor(strand_,
            [self = shared_from_this(), payload_length](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    if (self->on_error_) self->on_error_(self, ec);
                    return;
                }

                auto res = WirePacket::deserialize(ByteSpan{self->read_buffer_.data(), self->read_buffer_.size()});
                if (!res) {
                    LOG_WARN("Failed to deserialize packet from " + self->endpointStr() + ": " + std::string(res.error().message()));
                    if (self->on_error_) self->on_error_(self, asio::error::make_error_code(asio::error::operation_aborted));
                    return;
                }

                if (self->on_packet_) {
                    self->on_packet_(self, std::move(res->first));
                }

                self->doReadHeader(); // Next packet
            }
        )
    );
}

void PeerSession::doWrite() {
    if (write_queue_.empty()) return;

    asio::async_write(socket_,
        asio::buffer(write_queue_.front().data(), write_queue_.front().size()),
        asio::bind_executor(strand_,
            [self = shared_from_this()](std::error_code ec, std::size_t /*length*/) {
                if (ec) {
                    if (self->on_error_) self->on_error_(self, ec);
                    return;
                }

                self->write_queue_.pop_front();
                if (!self->write_queue_.empty()) {
                    self->doWrite();
                }
            }
        )
    );
}

}  // namespace blockchain::net
