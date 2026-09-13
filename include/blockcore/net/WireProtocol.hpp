#pragma once

// ==============================================================================
// BlockCore — Wire Protocol (Binary Packet Format)
// ==============================================================================
//
// Packet layout:
//   [Magic Bytes (4)] [Message Type (2)] [Payload Length (4)] [Checksum (4)] [Payload]
//
// Total header size: 14 bytes
// Maximum payload: 16 MB (kMaxPayloadSize)
// Checksum: first 4 bytes of SHA-256(Payload)
//
// All multi-byte fields are little-endian.
//
// ==============================================================================

#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"
#include "blockcore/net/INetworkProtocol.hpp"

#include <array>
#include <cstdint>
#include <span>
#include <vector>

namespace blockchain::net {

// ==============================================================================
// Wire Packet Header (14 bytes, fixed size)
// ==============================================================================

struct WireHeader {
    std::array<blockchain::Byte, 4> magic{};       ///< Magic bytes ("BLKC")
    MessageType                     msg_type{};     ///< Message type enum
    std::uint32_t                   payload_length{}; ///< Payload size in bytes
    std::array<blockchain::Byte, 4> checksum{};     ///< First 4 bytes of SHA-256(payload)

    static constexpr std::size_t kSize = 14;

    /// Serialize the header into a byte buffer
    void serialize(blockchain::ByteVec& buffer) const;

    /// Deserialize a header from a byte span (must be >= kSize bytes)
    [[nodiscard]] static auto deserialize(blockchain::ByteSpan data)
        -> blockchain::Result<WireHeader>;

    /// Validate magic bytes
    [[nodiscard]] auto validateMagic() const noexcept -> bool;
};

// ==============================================================================
// WirePacket — Complete framed message (header + payload)
// ==============================================================================

class WirePacket {
public:
    WirePacket() = default;

    /// Construct a packet with a message type and payload
    WirePacket(MessageType type, blockchain::ByteVec payload);

    // Move-only (contains a potentially large payload buffer)
    WirePacket(WirePacket&&) noexcept = default;
    WirePacket& operator=(WirePacket&&) noexcept = default;
    WirePacket(const WirePacket&) = delete;
    WirePacket& operator=(const WirePacket&) = delete;

    // --- Accessors ---

    [[nodiscard]] auto header() const noexcept -> const WireHeader& { return header_; }
    [[nodiscard]] auto messageType() const noexcept -> MessageType { return header_.msg_type; }
    [[nodiscard]] auto payloadLength() const noexcept -> std::uint32_t {
        return header_.payload_length;
    }

    /// Non-owning view into the payload (zero-copy)
    [[nodiscard]] auto payload() const noexcept -> blockchain::ByteSpan {
        return payload_;
    }

    /// Move the payload out (transfers ownership)
    [[nodiscard]] auto takePayload() -> blockchain::ByteVec {
        return std::move(payload_);
    }

    // --- Serialization ---

    /// Serialize the complete packet (header + payload) into a buffer
    [[nodiscard]] auto serialize() const -> blockchain::ByteVec;

    /// Deserialize a complete packet from a byte span
    /// @return The parsed packet and number of bytes consumed
    [[nodiscard]] static auto deserialize(blockchain::ByteSpan data)
        -> blockchain::Result<std::pair<WirePacket, std::size_t>>;

    // --- Validation ---

    /// Validate the packet: magic bytes, payload length, checksum
    [[nodiscard]] auto validate() const -> blockchain::VoidResult;

    // --- Factory methods for common message types ---

    [[nodiscard]] static auto createPing(std::uint64_t nonce) -> WirePacket;
    [[nodiscard]] static auto createPong(std::uint64_t nonce) -> WirePacket;
    [[nodiscard]] static auto createVersion(std::uint32_t version,
                                             std::uint64_t best_height,
                                             std::string_view node_id) -> WirePacket;
    [[nodiscard]] static auto createVerAck() -> WirePacket;

    /// Request block hashes starting from a height
    [[nodiscard]] static auto createGetBlocks(blockchain::BlockHeight start_height,
                                               std::uint16_t count) -> WirePacket;

    /// Reply with a list of block hashes (inventory)
    [[nodiscard]] static auto createInvBlock(std::span<const blockchain::Hash256> hashes) -> WirePacket;

    /// Request a batch of block headers
    [[nodiscard]] static auto createGetHeaders(std::span<const blockchain::Hash256> locator_hashes,
                                               const blockchain::Hash256& stop_hash) -> WirePacket;

    /// Reply with a batch of headers
    [[nodiscard]] static auto createHeaders(blockchain::ByteVec serialized_headers) -> WirePacket;

    /// Request full block data by hash
    [[nodiscard]] static auto createGetData(const blockchain::Hash256& block_hash) -> WirePacket;

    // --- Transactions ---
    [[nodiscard]] static auto createInvTx(std::span<const blockchain::Hash256> tx_hashes) -> WirePacket;
    [[nodiscard]] static auto createGetTx(const blockchain::Hash256& tx_hash) -> WirePacket;

    // --- Peer Discovery ---
    /// Request peer addresses
    [[nodiscard]] static auto createGetAddr() -> WirePacket;

    /// Reply with peer addresses (list of host:port strings)
    [[nodiscard]] static auto createAddr(std::span<const std::string> addresses) -> WirePacket;

private:
    WireHeader            header_{};
    blockchain::ByteVec   payload_{};

    /// Compute the checksum for the current payload
    void computeChecksum();
};

// ==============================================================================
// Wire Protocol Utilities
// ==============================================================================

/// Compute the checksum for a payload (first 4 bytes of SHA-256)
[[nodiscard]] auto computePayloadChecksum(blockchain::ByteSpan payload)
    -> std::array<blockchain::Byte, 4>;

/// Get a human-readable name for a message type
[[nodiscard]] auto messageTypeName(MessageType type) -> std::string_view;

}  // namespace blockchain::net
