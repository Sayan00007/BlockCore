#include <gtest/gtest.h>
#include "blockcore/core/Base58.hpp"
#include <string>
#include <vector>

using namespace blockchain::core;

TEST(Base58Test, EncodeDecodeEmpty) {
    std::vector<uint8_t> empty;
    EXPECT_EQ(encodeBase58(empty), "");
    
    auto dec = decodeBase58("");
    ASSERT_TRUE(dec.has_value());
    EXPECT_TRUE(dec.value().empty());
}

TEST(Base58Test, EncodeDecodeZeroes) {
    std::vector<uint8_t> zeroes = {0, 0, 0};
    EXPECT_EQ(encodeBase58(zeroes), "111");

    auto dec = decodeBase58("111");
    ASSERT_TRUE(dec.has_value());
    EXPECT_EQ(dec.value(), zeroes);
}

TEST(Base58Test, EncodeDecodeBasic) {
    std::vector<uint8_t> data = {0x00, 0x01, 0x02, 0x03, 0x04};
    std::string b58 = encodeBase58(data);
    EXPECT_FALSE(b58.empty());
    
    auto dec = decodeBase58(b58);
    ASSERT_TRUE(dec.has_value());
    EXPECT_EQ(dec.value(), data);
}

TEST(Base58Test, InvalidBase58Char) {
    auto dec = decodeBase58("111I11"); // 'I' is invalid in Base58
    EXPECT_FALSE(dec.has_value());
}

TEST(Base58Test, EncodeDecodeBase58Check) {
    std::vector<uint8_t> data = {0x1B, 0x01, 0x02, 0x03, 0x04}; // 0x1B is our 'B' prefix
    std::string b58c = encodeBase58Check(data);
    
    // The first character should be 'B' because 0x1B = 27 -> pszBase58[27] = 'U'? 
    // Wait, let's see. mapBase58 doesn't map directly 0x1B to a character. The entire big integer is encoded.
    // Actually, for Bitcoin, version 0x00 gives '1'. Version 0x1B will give something else.
    
    auto dec = decodeBase58Check(b58c);
    ASSERT_TRUE(dec.has_value());
    EXPECT_EQ(dec.value(), data);
}

TEST(Base58Test, Base58CheckInvalidChecksum) {
    std::vector<uint8_t> data = {0x1B, 0x01, 0x02, 0x03, 0x04};
    std::string b58c = encodeBase58Check(data);
    
    // Modify one character in the Base58 string
    if (b58c.back() == '1') {
        b58c.back() = '2';
    } else {
        b58c.back() = '1';
    }
    
    auto dec = decodeBase58Check(b58c);
    EXPECT_FALSE(dec.has_value());
}
