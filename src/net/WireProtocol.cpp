// ==============================================================================
// BlockCore — Wire Protocol Implementation
// ==============================================================================

#include "blockcore/net/WireProtocol.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/NetworkParams.hpp"

#include <cstring>
#include <string>

namespace blockchain::net {

using blockchain::Byte;
using blockchain::ByteVec;
using blockchain::ByteSpan;

// ==============================================================================
// Constants
// ==============================================================================

static constexpr std::uint32_t kMaxPayloadSize = 16 * 1024 * 1024;  // 16 MB

// ==============================================================================
// Serialization helpers (local, minimal — avoids pulling in core/SerializationUtils)
// ==============================================================================

namespace {

template <typename T>
void writeLE(ByteVec& buf, T value) {
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        buf.push_back(static_cast<Byte>((value >> (i * 8)) & 0xFF));
    }
}

template <typename T>
auto readLE(ByteSpan data, std::size_t& offset) -> T {
    T value = 0;
    for (std::size_t i = 0; i < sizeof(T); ++i) {
        value = static_cast<T>(value | static_cast<T>(static_cast<std::uint32_t>(data[offset + i]) << (i * 8)));
    }
    offset += sizeof(T);
    return value;
}

}  // namespace

// ==============================================================================
// computePayloadChecksum
// ==============================================================================

auto computePayloadChecksum(ByteSpan payload)
    -> std::array<Byte, 4> {
    auto hash = blockchain::core::crypto::sha256(payload);
    std::array<Byte, 4> checksum{};
    std::memcpy(checksum.data(), hash.data(), 4);
    return checksum;
}

// ==============================================================================
// messageTypeName
// ==============================================================================

auto messageTypeName(MessageType type) -> std::string_view {
    switch (type) {
        case MessageType::kVersion:     return "VERSION";
        case MessageType::kVerAck:      return "VERACK";
        case MessageType::kPing:        return "PING";
        case MessageType::kPong:        return "PONG";
        case MessageType::kBlock:       return "BLOCK";
        case MessageType::kBlockHeader: return "BLOCKHEADER";
        case MessageType::kGetBlocks:   return "GETBLOCKS";
        case MessageType::kGetData:     return "GETDATA";
        case MessageType::kInvBlock:    return "INVBLOCK";
        case MessageType::kGetHeaders:  return "GETHEADERS";
        case MessageType::kHeaders:     return "HEADERS";
        case MessageType::kTx:          return "TX";
        case MessageType::kInvTx:       return "INVTX";
        case MessageType::kGetTx:       return "GETTX";
        case MessageType::kGetAddr:     return "GETADDR";
        case MessageType::kAddr:        return "ADDR";
        case MessageType::kReject:      return "REJECT";
    }
    return "UNKNOWN";
}

// ==============================================================================
// WireHeader
// ==============================================================================

void WireHeader::serialize(ByteVec& buffer) const {
    // Magic (4 bytes)
    buffer.insert(buffer.end(), magic.begin(), magic.end());

    // Message type (2 bytes LE)
    writeLE<std::uint16_t>(buffer, static_cast<std::uint16_t>(msg_type));

    // Payload length (4 bytes LE)
    writeLE<std::uint32_t>(buffer, payload_length);

    // Checksum (4 bytes)
    buffer.insert(buffer.end(), checksum.begin(), checksum.end());
}

auto WireHeader::deserialize(ByteSpan data) -> blockchain::Result<WireHeader> {
    if (data.size() < kSize) {
        return blockchain::makeError(blockchain::ErrorCode::kBufferTooSmall,
                                     "WireHeader needs at least 14 bytes");
    }

    WireHeader header;
    std::size_t offset = 0;

    // Magic (4 bytes)
    std::memcpy(header.magic.data(), data.data() + offset, 4);
    offset += 4;

    // Message type (2 bytes LE)
    header.msg_type = static_cast<MessageType>(readLE<std::uint16_t>(data, offset));

    // Payload length (4 bytes LE)
    header.payload_length = readLE<std::uint32_t>(data, offset);

    // Checksum (4 bytes)
    std::memcpy(header.checksum.data(), data.data() + offset, 4);

    return header;
}

auto WireHeader::validateMagic() const noexcept -> bool {
    return magic == core::NetworkParams::active().magicBytes();
}

// ==============================================================================
// WirePacket
// ==============================================================================

WirePacket::WirePacket(MessageType type, ByteVec payload)
    : payload_(std::move(payload))
{
    header_.magic = core::NetworkParams::active().magicBytes();
    header_.msg_type = type;
    header_.payload_length = static_cast<std::uint32_t>(payload_.size());
    computeChecksum();
}

auto WirePacket::serialize() const -> ByteVec {
    ByteVec buffer;
    buffer.reserve(WireHeader::kSize + payload_.size());
    header_.serialize(buffer);
    buffer.insert(buffer.end(), payload_.begin(), payload_.end());
    return buffer;
}

auto WirePacket::deserialize(ByteSpan data)
    -> blockchain::Result<std::pair<WirePacket, std::size_t>> {

    // Parse header
    auto header_result = WireHeader::deserialize(data);
    if (!header_result) return std::unexpected(header_result.error());

    auto header = *header_result;

    // Validate magic
    if (!header.validateMagic()) {
        return blockchain::makeError(blockchain::ErrorCode::kInvalidMagicBytes,
                                     "Invalid magic bytes in wire header");
    }

    // Validate payload size
    if (header.payload_length > kMaxPayloadSize) {
        return blockchain::makeError(blockchain::ErrorCode::kPayloadTooLarge,
                                     "Payload exceeds 16 MB limit");
    }

    std::size_t total_size = WireHeader::kSize + header.payload_length;
    if (data.size() < total_size) {
        return blockchain::makeError(blockchain::ErrorCode::kBufferTooSmall,
                                     "Not enough data for complete packet");
    }

    // Extract payload
    ByteVec payload(data.begin() + WireHeader::kSize,
                    data.begin() + static_cast<std::ptrdiff_t>(total_size));

    // Verify checksum
    auto expected_checksum = computePayloadChecksum(
        ByteSpan{payload.data(), payload.size()});
    if (header.checksum != expected_checksum) {
        return blockchain::makeError(blockchain::ErrorCode::kChecksumMismatch,
                                     "Payload checksum verification failed");
    }

    WirePacket packet;
    packet.header_ = header;
    packet.payload_ = std::move(payload);

    return std::make_pair(std::move(packet), total_size);
}

auto WirePacket::validate() const -> blockchain::VoidResult {
    if (!header_.validateMagic()) {
        return blockchain::makeError(blockchain::ErrorCode::kInvalidMagicBytes,
                                     "Invalid magic bytes");
    }

    if (header_.payload_length > kMaxPayloadSize) {
        return blockchain::makeError(blockchain::ErrorCode::kPayloadTooLarge,
                                     "Payload exceeds 16 MB limit");
    }

    if (header_.payload_length != payload_.size()) {
        return blockchain::makeError(blockchain::ErrorCode::kSerializationFailed,
                                     "Header payload_length does not match actual payload size");
    }

    auto expected = computePayloadChecksum(ByteSpan{payload_.data(), payload_.size()});
    if (header_.checksum != expected) {
        return blockchain::makeError(blockchain::ErrorCode::kChecksumMismatch,
                                     "Payload checksum mismatch");
    }

    return {};
}

void WirePacket::computeChecksum() {
    header_.checksum = computePayloadChecksum(
        ByteSpan{payload_.data(), payload_.size()});
}

// ==============================================================================
// Factory methods
// ==============================================================================

auto WirePacket::createPing(std::uint64_t nonce) -> WirePacket {
    ByteVec payload;
    writeLE<std::uint64_t>(payload, nonce);
    return WirePacket(MessageType::kPing, std::move(payload));
}

auto WirePacket::createPong(std::uint64_t nonce) -> WirePacket {
    ByteVec payload;
    writeLE<std::uint64_t>(payload, nonce);
    return WirePacket(MessageType::kPong, std::move(payload));
}

auto WirePacket::createVersion(std::uint32_t version,
                                std::uint64_t best_height,
                                std::string_view node_id) -> WirePacket {
    ByteVec payload;
    writeLE<std::uint32_t>(payload, version);
    writeLE<std::uint64_t>(payload, best_height);

    // Node ID: length-prefixed string (1-byte length + string bytes)
    auto id_len = static_cast<std::uint8_t>(
        std::min(node_id.size(), static_cast<std::size_t>(255)));
    payload.push_back(static_cast<Byte>(id_len));
    for (std::size_t i = 0; i < id_len; ++i) {
        payload.push_back(static_cast<Byte>(node_id[i]));
    }

    return WirePacket(MessageType::kVersion, std::move(payload));
}

auto WirePacket::createVerAck() -> WirePacket {
    return WirePacket(MessageType::kVerAck, ByteVec{});
}

auto WirePacket::createGetBlocks(blockchain::BlockHeight start_height,
                                  std::uint16_t count) -> WirePacket {
    ByteVec payload;
    writeLE<std::uint64_t>(payload, start_height);
    writeLE<std::uint16_t>(payload, count);
    return WirePacket(MessageType::kGetBlocks, std::move(payload));
}

auto WirePacket::createInvBlock(std::span<const blockchain::Hash256> hashes) -> WirePacket {
    ByteVec payload;
    // Write number of hashes (2 bytes LE)
    writeLE<std::uint16_t>(payload, static_cast<std::uint16_t>(hashes.size()));
    // Write each hash (32 bytes raw)
    for (const auto& hash : hashes) {
        payload.insert(payload.end(), hash.begin(), hash.end());
    }
    return WirePacket(MessageType::kInvBlock, std::move(payload));
}

auto WirePacket::createGetHeaders(std::span<const blockchain::Hash256> locator_hashes,
                                           const blockchain::Hash256& stop_hash) -> WirePacket {
    ByteVec payload;
    writeLE<std::uint16_t>(payload, static_cast<std::uint16_t>(locator_hashes.size()));
    for (const auto& hash : locator_hashes) {
        payload.insert(payload.end(), hash.begin(), hash.end());
    }
    payload.insert(payload.end(), stop_hash.begin(), stop_hash.end());
    return WirePacket(MessageType::kGetHeaders, std::move(payload));
}

auto WirePacket::createHeaders(blockchain::ByteVec serialized_headers) -> WirePacket {
    return WirePacket(MessageType::kHeaders, std::move(serialized_headers));
}

auto WirePacket::createGetData(const blockchain::Hash256& block_hash) -> WirePacket {
    ByteVec payload;
    payload.insert(payload.end(), block_hash.begin(), block_hash.end());
    return WirePacket(MessageType::kGetData, std::move(payload));
}

auto WirePacket::createInvTx(std::span<const blockchain::Hash256> tx_hashes) -> WirePacket {
    ByteVec payload;
    // Write number of hashes (2 bytes LE)
    writeLE<std::uint16_t>(payload, static_cast<std::uint16_t>(tx_hashes.size()));
    // Write each hash (32 bytes raw)
    for (const auto& hash : tx_hashes) {
        payload.insert(payload.end(), hash.begin(), hash.end());
    }
    return WirePacket(MessageType::kInvTx, std::move(payload));
}

auto WirePacket::createGetTx(const blockchain::Hash256& tx_hash) -> WirePacket {
    ByteVec payload;
    payload.insert(payload.end(), tx_hash.begin(), tx_hash.end());
    return WirePacket(MessageType::kGetTx, std::move(payload));
}

auto WirePacket::createGetAddr() -> WirePacket {
    return WirePacket(MessageType::kGetAddr, ByteVec{});
}

auto WirePacket::createAddr(std::span<const std::string> addresses) -> WirePacket {
    ByteVec payload;
    // Write number of addresses (2 bytes LE)
    // We cap to max 1000 addresses to avoid oversized packets
    std::uint16_t count = static_cast<std::uint16_t>(std::min(addresses.size(), static_cast<std::size_t>(1000)));
    writeLE<std::uint16_t>(payload, count);
    
    for (std::size_t i = 0; i < count; ++i) {
        const auto& addr = addresses[i];
        auto len = static_cast<std::uint8_t>(std::min(addr.size(), static_cast<std::size_t>(255)));
        payload.push_back(static_cast<Byte>(len));
        for (std::size_t j = 0; j < len; ++j) {
            payload.push_back(static_cast<Byte>(addr[j]));
        }
    }
    return WirePacket(MessageType::kAddr, std::move(payload));
}

}  // namespace blockchain::net
