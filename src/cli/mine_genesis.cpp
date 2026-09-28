#include "blockcore/core/Block.hpp"
#include "blockcore/core/NetworkParams.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/util/Logger.hpp"

#include <iostream>
#include <iomanip>

using namespace blockchain::core;

bool checkProofOfWork(const blockchain::Hash256& hash, uint32_t nBits) {
    if (nBits == 0x1e0fffff) {
        if (hash[31] == std::byte{0} && hash[30] == std::byte{0} && (std::to_integer<uint8_t>(hash[29]) <= 0x0f)) {
            return true;
        }
    }
    return false;
}

int main() {
    NetworkParams::setActiveNetwork(NetworkType::kMainnet);
    
    std::cout << "Generating Mainnet Genesis Block...\n";
    std::cout << "Message: " << NetworkParams::active().genesisMessage() << "\n";
    std::cout << "Timestamp: " << NetworkParams::active().genesisTimestamp() << "\n";
    
    Block genesis = createGenesisBlock();
    
    std::cout << "Merkle Root: " << blockchain::core::crypto::hashToHex(genesis.header().merkle_root) << "\n";
    
    uint32_t nonce = 0;
    while (true) {
        genesis.mutableHeader().nonce = nonce;
        genesis.mutableHeader().hash_computed = false;
        const auto& hash = genesis.header().computeHash();
        
        if (checkProofOfWork(hash, genesis.header().difficulty_target)) {
            std::cout << "\nValid Genesis Block Found!\n";
            std::cout << "Nonce: " << nonce << "\n";
            std::cout << "Hash: " << blockchain::core::crypto::hashToHex(hash) << "\n";
            break;
        }
        
        if (nonce % 1000000 == 0) {
            std::cout << "Searching... nonce = " << nonce << "\r" << std::flush;
        }
        nonce++;
    }
    
    return 0;
}
