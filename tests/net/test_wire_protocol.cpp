#include <gtest/gtest.h>
#include "blockcore/net/WireProtocol.hpp"

using namespace blockchain::net;
using blockchain::Byte;
using blockchain::ByteVec;
using blockchain::ByteSpan;

TEST(WireProtocolTest, PingPongRoundTrip) {
    auto ping = WirePacket::createPing(42);
    EXPECT_EQ(ping.messageType(), MessageType::kPing);
    EXPECT_TRUE(ping.validate().has_value());

    auto serialized = ping.serialize();
    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_TRUE(result.has_value());

    auto& [packet, consumed] = *result;
    EXPECT_EQ(consumed, serialized.size());
    EXPECT_EQ(packet.messageType(), MessageType::kPing);
    EXPECT_EQ(packet.payloadLength(), 8u);
}

TEST(WireProtocolTest, VersionRoundTrip) {
    auto version = WirePacket::createVersion(1, 100, "testnode");
    EXPECT_EQ(version.messageType(), MessageType::kVersion);
    EXPECT_TRUE(version.validate().has_value());

    auto serialized = version.serialize();
    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_TRUE(result.has_value());

    auto& [packet, consumed] = *result;
    EXPECT_EQ(packet.messageType(), MessageType::kVersion);
    EXPECT_EQ(consumed, serialized.size());
}

TEST(WireProtocolTest, VerAckRoundTrip) {
    auto verack = WirePacket::createVerAck();
    EXPECT_EQ(verack.messageType(), MessageType::kVerAck);
    EXPECT_EQ(verack.payloadLength(), 0u);
    EXPECT_TRUE(verack.validate().has_value());

    auto serialized = verack.serialize();
    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_TRUE(result.has_value());

    auto& [packet, consumed] = *result;
    EXPECT_EQ(packet.messageType(), MessageType::kVerAck);
    EXPECT_EQ(packet.payloadLength(), 0u);
}

TEST(WireProtocolTest, ChecksumTamperDetection) {
    auto ping = WirePacket::createPing(99);
    auto serialized = ping.serialize();

    // Tamper with the payload (last byte)
    serialized.back() = static_cast<Byte>(
        static_cast<std::uint8_t>(serialized.back()) ^ 0xFF);

    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), blockchain::ErrorCode::kChecksumMismatch);
}

TEST(WireProtocolTest, InvalidMagicBytes) {
    auto ping = WirePacket::createPing(1);
    auto serialized = ping.serialize();

    // Corrupt magic bytes
    serialized[0] = Byte{'X'};

    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), blockchain::ErrorCode::kInvalidMagicBytes);
}

TEST(WireProtocolTest, BufferTooSmall) {
    ByteVec tiny = {Byte{0}, Byte{1}, Byte{2}};
    auto result = WirePacket::deserialize(ByteSpan{tiny.data(), tiny.size()});
    ASSERT_FALSE(result.has_value());
    EXPECT_EQ(result.error().code(), blockchain::ErrorCode::kBufferTooSmall);
}

TEST(WireProtocolTest, MessageTypeNames) {
    EXPECT_EQ(messageTypeName(MessageType::kPing), "PING");
    EXPECT_EQ(messageTypeName(MessageType::kPong), "PONG");
    EXPECT_EQ(messageTypeName(MessageType::kVersion), "VERSION");
    EXPECT_EQ(messageTypeName(MessageType::kBlock), "BLOCK");
    EXPECT_EQ(messageTypeName(MessageType::kTx), "TX");
}

TEST(WireProtocolTest, HeaderSerializeSize) {
    WireHeader header;
    ByteVec buffer;
    header.serialize(buffer);
    EXPECT_EQ(buffer.size(), WireHeader::kSize);
}

TEST(WireProtocolTest, CustomPayloadRoundTrip) {
    ByteVec payload = {Byte{0xDE}, Byte{0xAD}, Byte{0xBE}, Byte{0xEF}};
    WirePacket packet(MessageType::kBlock, std::move(payload));

    EXPECT_TRUE(packet.validate().has_value());

    auto serialized = packet.serialize();
    auto result = WirePacket::deserialize(ByteSpan{serialized.data(), serialized.size()});
    ASSERT_TRUE(result.has_value());

    auto& [decoded, consumed] = *result;
    EXPECT_EQ(decoded.messageType(), MessageType::kBlock);
    EXPECT_EQ(decoded.payloadLength(), 4u);

    auto decoded_payload = decoded.payload();
    EXPECT_EQ(static_cast<std::uint8_t>(decoded_payload[0]), 0xDE);
    EXPECT_EQ(static_cast<std::uint8_t>(decoded_payload[1]), 0xAD);
    EXPECT_EQ(static_cast<std::uint8_t>(decoded_payload[2]), 0xBE);
    EXPECT_EQ(static_cast<std::uint8_t>(decoded_payload[3]), 0xEF);
}
