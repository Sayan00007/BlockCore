// ==============================================================================
// BlockCore — Crypto Unit Tests
// ==============================================================================

#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Types.hpp"

#include <gtest/gtest.h>

#include <array>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

using namespace blockchain;
using namespace blockchain::core::crypto;

// ==============================================================================
// SHA-256 Known-Answer Tests
// ==============================================================================

class Sha256Test : public ::testing::Test {};

TEST_F(Sha256Test, EmptyInput) {
    // SHA-256("") = e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855
    ByteVec empty;
    auto hash = sha256(ByteSpan{empty.data(), 0});
    auto hex = hashToHex(hash);
    EXPECT_EQ(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855");
}

TEST_F(Sha256Test, AbcInput) {
    // SHA-256("abc") = ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad
    std::string msg = "abc";
    // Convert char to Byte
    ByteVec bytes;
    for (char c : msg) {
        bytes.push_back(static_cast<Byte>(c));
    }
    auto hash = sha256(ByteSpan{bytes.data(), bytes.size()});
    auto hex = hashToHex(hash);
    EXPECT_EQ(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

TEST_F(Sha256Test, DoubleSha256) {
    // doubleSha256("abc") = SHA-256(SHA-256("abc"))
    std::string msg = "abc";
    ByteVec bytes;
    for (char c : msg) {
        bytes.push_back(static_cast<Byte>(c));
    }

    auto single = sha256(ByteSpan{bytes.data(), bytes.size()});
    auto expected = sha256(ByteSpan{single.data(), single.size()});
    auto actual = doubleSha256(ByteSpan{bytes.data(), bytes.size()});

    EXPECT_EQ(actual, expected);
}

// ==============================================================================
// Streaming SHA-256 Hasher
// ==============================================================================

TEST_F(Sha256Test, StreamingHasherMatchesSingleShot) {
    std::string msg = "The quick brown fox jumps over the lazy dog";
    ByteVec bytes;
    for (char c : msg) {
        bytes.push_back(static_cast<Byte>(c));
    }

    auto single_shot = sha256(ByteSpan{bytes.data(), bytes.size()});

    // Feed in chunks
    Sha256Hasher hasher;
    auto mid = bytes.size() / 2;
    hasher.update(ByteSpan{bytes.data(), mid});
    hasher.update(ByteSpan{bytes.data() + mid, bytes.size() - mid});
    auto streamed = hasher.finalize();

    EXPECT_EQ(streamed, single_shot);
}

TEST_F(Sha256Test, StreamingHasherReset) {
    std::string msg = "abc";
    ByteVec bytes;
    for (char c : msg) {
        bytes.push_back(static_cast<Byte>(c));
    }

    Sha256Hasher hasher;
    hasher.update(ByteSpan{bytes.data(), bytes.size()});
    (void)hasher.finalize();

    // Reset and hash again — should produce same result
    hasher.reset();
    hasher.update(ByteSpan{bytes.data(), bytes.size()});
    auto hash = hasher.finalize();
    auto hex = hashToHex(hash);
    EXPECT_EQ(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad");
}

// ==============================================================================
// Hash Utilities
// ==============================================================================

TEST(HashUtilsTest, HashToHexAndBack) {
    // Create a known hash
    Hash256 original{};
    for (std::size_t i = 0; i < kHashSize; ++i) {
        original[i] = static_cast<Byte>(i);
    }

    auto hex = hashToHex(original);
    EXPECT_EQ(hex.size(), 64u);

    auto parsed = hexToHash(hex);
    ASSERT_TRUE(parsed.has_value());
    EXPECT_EQ(*parsed, original);
}

TEST(HashUtilsTest, HexToHashInvalidLength) {
    auto result = hexToHash("abcdef");  // Too short
    EXPECT_FALSE(result.has_value());
}

TEST(HashUtilsTest, HexToHashInvalidChars) {
    std::string bad_hex(64, 'g');  // Invalid hex chars
    auto result = hexToHash(bad_hex);
    EXPECT_FALSE(result.has_value());
}

// ==============================================================================
// ECDSA Sign / Verify
// ==============================================================================

class EcdsaTest : public ::testing::Test {};

TEST_F(EcdsaTest, GenerateKeyPairProducesValidSizes) {
    auto result = generateKeyPair();
    ASSERT_TRUE(result.has_value()) << "Key generation failed";

    auto& [priv, pub] = *result;
    EXPECT_EQ(priv.size(), 33u) << "Private key should be 33 bytes";
    EXPECT_EQ(pub.size(), 34u) << "Public key should be 34 bytes (compressed)";

    // Compressed key prefix should be 0x02 or 0x03 (with scheme byte first)
    auto scheme = static_cast<std::uint8_t>(pub[0]);
    EXPECT_EQ(scheme, 0); // SECP256K1
    auto prefix = static_cast<std::uint8_t>(pub[1]);
    EXPECT_TRUE(prefix == 0x02 || prefix == 0x03) << "Invalid compressed key prefix";
}

TEST_F(EcdsaTest, SignAndVerifyRoundTrip) {
    auto keypair = generateKeyPair();
    ASSERT_TRUE(keypair.has_value());
    auto& [priv, pub] = *keypair;

    // Create a message hash
    std::string msg = "test message";
    ByteVec msg_bytes;
    for (char c : msg) {
        msg_bytes.push_back(static_cast<Byte>(c));
    }
    auto msg_hash = sha256(ByteSpan{msg_bytes.data(), msg_bytes.size()});

    // Sign
    auto sig_result = sign(msg_hash, ByteSpan{priv.data(), priv.size()});
    ASSERT_TRUE(sig_result.has_value()) << "Signing failed";

    // Verify
    bool valid = verifySignature(msg_hash,
                                 ByteSpan{sig_result->data(), sig_result->size()},
                                 ByteSpan{pub.data(), pub.size()});
    EXPECT_TRUE(valid) << "Signature verification failed";
}

TEST_F(EcdsaTest, VerifyRejectsTamperedSignature) {
    auto keypair = generateKeyPair();
    ASSERT_TRUE(keypair.has_value());
    auto& [priv, pub] = *keypair;

    std::string msg = "authentic message";
    ByteVec msg_bytes;
    for (char c : msg) {
        msg_bytes.push_back(static_cast<Byte>(c));
    }
    auto msg_hash = sha256(ByteSpan{msg_bytes.data(), msg_bytes.size()});

    auto sig = sign(msg_hash, ByteSpan{priv.data(), priv.size()});
    ASSERT_TRUE(sig.has_value());

    // Tamper with the signature
    auto tampered = *sig;
    if (!tampered.empty()) {
        tampered[0] = static_cast<Byte>(static_cast<std::uint8_t>(tampered[0]) ^ 0xFF);
    }

    bool valid = verifySignature(msg_hash,
                                 ByteSpan{tampered.data(), tampered.size()},
                                 ByteSpan{pub.data(), pub.size()});
    EXPECT_FALSE(valid) << "Tampered signature should not verify";
}

TEST_F(EcdsaTest, VerifyRejectsDifferentMessage) {
    auto keypair = generateKeyPair();
    ASSERT_TRUE(keypair.has_value());
    auto& [priv, pub] = *keypair;

    std::string msg1 = "original message";
    std::string msg2 = "different message";
    ByteVec b1, b2;
    for (char c : msg1) b1.push_back(static_cast<Byte>(c));
    for (char c : msg2) b2.push_back(static_cast<Byte>(c));

    auto hash1 = sha256(ByteSpan{b1.data(), b1.size()});
    auto hash2 = sha256(ByteSpan{b2.data(), b2.size()});

    auto sig = sign(hash1, ByteSpan{priv.data(), priv.size()});
    ASSERT_TRUE(sig.has_value());

    bool valid = verifySignature(hash2,
                                 ByteSpan{sig->data(), sig->size()},
                                 ByteSpan{pub.data(), pub.size()});
    EXPECT_FALSE(valid) << "Signature for different message should not verify";
}

// ==============================================================================
// Difficulty Utilities
// ==============================================================================

TEST(DifficultyTest, ExpandTargetAndMeetsDifficulty) {
    // Easy target: 0x1f00ffff
    DifficultyTarget easy_target = 0x1f00ffff;
    (void)expandTarget(easy_target);

    // A null hash (all zeros) should meet any non-zero difficulty
    EXPECT_TRUE(meetsDifficulty(kNullHash, easy_target));
}

TEST(DifficultyTest, HighHashFailsDifficulty) {
    // Use a very hard target
    DifficultyTarget hard_target = 0x03000001;  // Very low target
    (void)expandTarget(hard_target);

    // A hash of all 0xFF should NOT meet a hard difficulty
    Hash256 high_hash{};
    for (auto& b : high_hash) b = Byte{0xFF};

    EXPECT_FALSE(meetsDifficulty(high_hash, hard_target));
}
