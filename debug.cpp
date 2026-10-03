#include "blockcore/core/Chain.hpp"
#include "blockcore/core/Block.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Transaction.hpp"
#include <iostream>

using namespace blockchain::core;

int main() {
    Chain chain;
    (void)chain.initialize(nullptr);
    
    blockchain::DifficultyTarget target = chain.currentDifficulty();
    std::cout << "Target: " << std::hex << target << std::endl;
    
    auto expanded = crypto::expandTarget(target);
    std::cout << "Expanded: ";
    for (std::size_t i = 0; i < 4; i++) std::cout << std::hex << static_cast<int>(static_cast<std::uint8_t>(expanded[i])) << " ";
    std::cout << std::endl;
    
    BlockHeader header;
    header.prev_hash = chain.tip()->hash();
    header.difficulty_target = target;
    
    Transaction coinbase = createCoinbaseTx(1, Chain::blockReward(1), {});
    std::vector<Transaction> txs;
    txs.push_back(std::move(coinbase));
    
    auto block = std::make_unique<Block>(std::move(header), std::move(txs));
    block->mutableHeader().merkle_root = block->computeMerkleRoot();
    
    int tries = 0;
    while (!crypto::meetsDifficulty(block->hash(), block->difficultyTarget())) {
        block->setNonce(block->nonce() + 1);
        tries++;
    }
    std::cout << "Mined in " << std::dec << tries << " tries." << std::endl;
    
    return 0;
}
