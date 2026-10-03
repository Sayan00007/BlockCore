#include <gtest/gtest.h>
#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Miner.hpp"
#include "blockcore/core/Block.hpp"
#include "blockcore/core/Crypto.hpp"
#include <iostream>

using namespace blockchain::core;

TEST(Debug, WhyAddBlockFails) {
    Chain chain;
    chain.initialize(nullptr);
    
    BlockHeader header;
    header.prev_hash = chain.tip()->hash();
    header.difficulty_target = chain.currentDifficulty();
    
    Transaction coinbase = createCoinbaseTx(1, Chain::blockReward(1), {});
    std::vector<Transaction> txs;
    txs.push_back(std::move(coinbase));
    
    auto block = std::make_unique<Block>(std::move(header), std::move(txs));
    block->mutableHeader().merkle_root = block->computeMerkleRoot();
    
    while (!crypto::meetsDifficulty(block->hash(), block->difficultyTarget())) {
        block->setNonce(block->nonce() + 1);
    }
    
    auto res = chain.addBlock(std::move(block));
    if (!res) {
        std::cerr << "addBlock failed: " << static_cast<int>(res.error().code()) << " - " << res.error().message() << std::endl;
    } else {
        std::cerr << "addBlock SUCCESS!" << std::endl;
    }
}
