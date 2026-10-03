#include <gtest/gtest.h>
#include "blockcore/wallet/WalletManager.hpp"
#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/storage/MemoryStorage.hpp"
#include <memory>
#include <filesystem>

using namespace blockchain;
using namespace blockchain::wallet;
using namespace blockchain::core;

class WalletManagerTest : public ::testing::Test {
protected:
    void SetUp() override {
        storage = std::make_shared<MemoryStorage>();
        ASSERT_TRUE(storage->open("").has_value());
        
        chain = std::make_shared<Chain>();
        ASSERT_TRUE(chain->initialize(storage).has_value());

        wallet = std::make_shared<Wallet>();
        wallet_manager = std::make_unique<WalletManager>(wallet, *chain);
    }

    std::shared_ptr<MemoryStorage> storage;
    std::shared_ptr<Chain> chain;
    std::shared_ptr<Wallet> wallet;
    std::unique_ptr<WalletManager> wallet_manager;
};

TEST_F(WalletManagerTest, InitialBalanceIsZero) {
    EXPECT_EQ(wallet_manager->getBalance(), 0);
}

TEST_F(WalletManagerTest, CreateTransactionInsufficientFunds) {
    Wallet temp_wallet;
    ASSERT_TRUE(temp_wallet.initializeNew().has_value());
    auto addr_res = temp_wallet.generateNewAddress();
    ASSERT_TRUE(addr_res.has_value());

    auto tx_res = wallet_manager->createTransaction(addr_res.value(), 1000, 10);
    ASSERT_FALSE(tx_res.has_value());
    EXPECT_EQ(tx_res.error().code(), ErrorCode::kInsufficientFunds);
}
