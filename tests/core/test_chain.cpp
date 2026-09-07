#include <gtest/gtest.h>
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Block.hpp"
#include "blockcore/core/Crypto.hpp"

using namespace blockchain::core;

class ChainTest : public ::testing::Test {
protected:
    void SetUp() override {
        chain = std::make_unique<Chain>();
        auto result = chain->initialize(nullptr);
        ASSERT_TRUE(result.has_value());
    }

    std::unique_ptr<Chain> chain;

    // Helper to create a valid block extending the current tip
    std::unique_ptr<Block> createNextBlock() {
        auto tip = chain->tip();
        
        BlockHeader header;
        header.prev_hash = tip->hash();
        header.difficulty_target = chain->calculateNextDifficulty();
        header.timestamp = tip->timestamp() + kTargetSpacing;

        // Add dummy coinbase
        Transaction coinbase = createCoinbaseTx(chain->height() + 1, Chain::blockReward(chain->height() + 1), {});

        std::vector<Transaction> txs;
        txs.push_back(std::move(coinbase));

        auto block = std::make_unique<Block>(std::move(header), std::move(txs));
        block->mutableHeader().merkle_root = block->computeMerkleRoot();

        // Mine the block
        while (!crypto::meetsDifficulty(block->hash(), block->difficultyTarget())) {
            block->setNonce(block->nonce() + 1);
        }

        return block;
    }
};

TEST_F(ChainTest, InitializationCreatesGenesisBlock) {
    EXPECT_EQ(chain->height(), 0);
    auto tip = chain->tip();
    ASSERT_NE(tip, nullptr);
    EXPECT_TRUE(chain->containsBlock(tip->hash()));
}

TEST_F(ChainTest, AddValidBlockExtendsChain) {
    auto block = createNextBlock();
    auto hash = block->hash();
    
    auto result = chain->addBlock(std::move(block));
    ASSERT_TRUE(result.has_value()) << "Failed with error: " << static_cast<int>(result.error().code());
    
    EXPECT_EQ(chain->height(), 1);
    EXPECT_EQ(chain->tip()->hash(), hash);
    EXPECT_TRUE(chain->containsBlock(hash));
}

TEST_F(ChainTest, UtxoSetUpdatedOnNewBlock) {
    auto block = createNextBlock();
    auto tx_hash = block->transactions()[0].hash();
    
    auto result = chain->addBlock(std::move(block));
    ASSERT_TRUE(result.has_value()) << "Failed with error: " << static_cast<int>(result.error().code());
    
    // The coinbase output should now be in the UTXO set
    TxOutPoint outpoint{tx_hash, 0};
    EXPECT_TRUE(chain->hasUtxo(outpoint));
    
    auto utxo = chain->getUtxo(outpoint);
    ASSERT_TRUE(utxo.has_value());
    EXPECT_EQ(utxo->output.value, Chain::blockReward(1));
    EXPECT_TRUE(utxo->is_coinbase);
}

TEST_F(ChainTest, DifficultyRetargeting) {
    // Add blocks until the retarget interval
    for (std::uint32_t i = 0; i < kRetargetInterval + 2; ++i) {
        auto block = createNextBlock();
        auto result = chain->addBlock(std::move(block));
        ASSERT_TRUE(result.has_value()) << "Failed to add block " << i << " with error code " << static_cast<int>(result.error().code());
    }
    
    EXPECT_EQ(chain->height(), kRetargetInterval + 2);
    EXPECT_EQ(chain->calculateNextDifficulty(), chain->tip()->difficultyTarget());
}
