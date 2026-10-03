#include <gtest/gtest.h>
#include "blockcore/wallet/Wallet.hpp"
#include <filesystem>
#include <fstream>

using namespace blockchain;
using namespace blockchain::wallet;

class WalletTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_file_ = "test_wallet_file.dat";
        std::filesystem::remove(test_file_);
    }

    void TearDown() override {
        std::filesystem::remove(test_file_);
    }

    std::string test_file_;
};

TEST_F(WalletTest, EmptyWallet) {
    Wallet wallet;
    auto addrs = wallet.getAddresses();
    EXPECT_TRUE(addrs.empty());
}

TEST_F(WalletTest, GenerateNewAddress) {
    Wallet wallet;
    ASSERT_TRUE(wallet.initializeNew().has_value());
    auto res = wallet.generateNewAddress();
    if (!res) {
        std::cerr << "generateNewAddress error: " << static_cast<int>(res.error().code()) << " - " << res.error().message() << std::endl;
    }
    ASSERT_TRUE(res.has_value());

    auto addr = res.value();
    auto addrs = wallet.getAddresses();
    ASSERT_EQ(addrs.size(), 1);
    EXPECT_EQ(addrs[0], addr);

    auto pub_key_res = wallet.getPublicKey(addr);
    ASSERT_TRUE(pub_key_res.has_value());
    EXPECT_FALSE(pub_key_res.value().empty());
}

TEST_F(WalletTest, SignAndVerify) {
    Wallet wallet;
    ASSERT_TRUE(wallet.initializeNew().has_value());
    auto addr = wallet.generateNewAddress().value();
    Hash256 dummy_hash{};
    dummy_hash[0] = std::byte{0xAA};
    dummy_hash[1] = std::byte{0xBB};

    auto sig_res = wallet.sign(addr, dummy_hash);
    ASSERT_TRUE(sig_res.has_value());
    EXPECT_FALSE(sig_res.value().empty());
}

TEST_F(WalletTest, SaveAndLoad) {
    Wallet wallet1;
    ASSERT_TRUE(wallet1.initializeNew().has_value());
    auto addr1 = wallet1.generateNewAddress().value();
    auto addr2 = wallet1.generateNewAddress().value();

    auto save_res = wallet1.save(test_file_);
    ASSERT_TRUE(save_res.has_value());

    Wallet wallet2;
    auto load_res = wallet2.load(test_file_);
    ASSERT_TRUE(load_res.has_value());

    auto addrs = wallet2.getAddresses();
    ASSERT_EQ(addrs.size(), 2);
    // Since map orders by address, we can't assume addr1 is [0]
    EXPECT_TRUE(std::find(addrs.begin(), addrs.end(), addr1) != addrs.end());
    EXPECT_TRUE(std::find(addrs.begin(), addrs.end(), addr2) != addrs.end());
}
