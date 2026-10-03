#include <gtest/gtest.h>
#include "blockcore/core/Miner.hpp"
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Mempool.hpp"
#include "blockcore/storage/IStorageEngine.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/util/Logger.hpp"

#include <chrono>
#include <thread>
#include <memory>
#include <vector>

using namespace blockchain;
using namespace blockchain::core;

class MinerTest : public ::testing::Test {
protected:
    void SetUp() override {
        chain = std::make_unique<Chain>();
        auto res = chain->initialize(nullptr);
        ASSERT_TRUE(res);

        mempool = std::make_unique<Mempool>(*chain);
        miner = std::make_unique<Miner>(*chain, *mempool);
    }
    
    void TearDown() override {
        if (miner->isMining()) {
            miner->stop();
        }
    }

    std::unique_ptr<Chain> chain;
    std::unique_ptr<Mempool> mempool;
    std::unique_ptr<Miner> miner;
};

TEST_F(MinerTest, StartsAndStopsSafely) {
    EXPECT_FALSE(miner->isMining());
    
    PublicKey key{}; // dummy key
    miner->start(key, "test");
    EXPECT_TRUE(miner->isMining());
    
    miner->stop();
    EXPECT_FALSE(miner->isMining());
}

TEST_F(MinerTest, MinesBlockSuccessfully) {
    PublicKey miner_key;
    miner_key.resize(33);
    // Fill miner_key with something
    for (std::size_t i = 0; i < miner_key.size(); ++i) {
        miner_key[i] = static_cast<Byte>(i);
    }

    auto initial_height = chain->height();
    
    // Start miner
    miner->start(miner_key, "MinerTest");
    
    // Wait for the miner to mine a block (should be very fast on regtest difficulty)
    // The difficulty target should be easy enough that it finds it in a few milliseconds.
    // However, let's give it up to 5 seconds.
    auto start_time = std::chrono::steady_clock::now();
    bool mined = false;
    
    while (std::chrono::steady_clock::now() - start_time < std::chrono::seconds(5)) {
        if (chain->height() > initial_height) {
            mined = true;
            break;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }
    
    miner->stop();
    
    EXPECT_TRUE(mined);
    EXPECT_GE(chain->height(), initial_height + 1);
    
    auto tip = chain->tip();
    ASSERT_TRUE(tip != nullptr);
    
    // Check if the coinbase contains our miner message
    ASSERT_FALSE(tip->transactions().empty());
    auto& coinbase_tx = tip->transactions()[0];
    EXPECT_TRUE(coinbase_tx.isCoinbase());
    
    // Check the miner message in the output pubkey script (since we put it there in Miner.cpp)
    ASSERT_FALSE(coinbase_tx.outputs().empty());
    auto& script = coinbase_tx.outputs()[0].pubkey_script;
    
    // We appended OP_RETURN (0x6a) and "MinerTest"
    // Let's find "MinerTest" in the script
    std::string expected_msg = "MinerTest";
    std::string script_str;
    for (auto b : script) script_str += static_cast<char>(b);
    
    EXPECT_TRUE(script_str.find(expected_msg) != std::string::npos);
}
