#include <gtest/gtest.h>
#include "blockcore/core/Mempool.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Crypto.hpp"

using namespace blockchain::core;

class MempoolTest : public ::testing::Test {
protected:
    void SetUp() override {
        chain = std::make_unique<Chain>();
        auto res = chain->initialize(nullptr);
        ASSERT_TRUE(res.has_value());
        mempool = std::make_unique<Mempool>(*chain);
    }

    std::unique_ptr<Chain> chain;
    std::unique_ptr<Mempool> mempool;
};

TEST_F(MempoolTest, InitiallyEmpty) {
    EXPECT_EQ(mempool->size(), 0u);
}

TEST_F(MempoolTest, Clear) {
    mempool->clear();
    EXPECT_EQ(mempool->size(), 0u);
}

TEST_F(MempoolTest, ContainsReturnsFalseForMissing) {
    blockchain::Hash256 dummy{};
    EXPECT_FALSE(mempool->contains(dummy));
}

TEST_F(MempoolTest, GetPendingTransactionsEmpty) {
    auto pending = mempool->getPendingTransactions();
    EXPECT_TRUE(pending.empty());
}
