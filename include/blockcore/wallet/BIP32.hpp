#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace blockchain::wallet {

constexpr uint32_t kBIP32HardenedIndex = 0x80000000;

struct HDNode {
    ByteVec private_key; // 32 bytes
    ByteVec chain_code;  // 32 bytes
    uint8_t depth;
    uint32_t child_num;
    uint32_t parent_fingerprint;

    // Derived public key (33 bytes compressed)
    [[nodiscard]] auto getPublicKey() const -> Result<ByteVec>;
};

class BIP32 {
public:
    /// Derive the master node from a 64-byte BIP39 seed
    [[nodiscard]] static auto deriveMasterNode(ByteSpan seed) -> Result<HDNode>;

    /// Derive a child node given a parent node and an index
    [[nodiscard]] static auto deriveChildNode(const HDNode& parent, uint32_t index) -> Result<HDNode>;

    /// Derive a node along a given path, e.g. "m/44'/0'/0'/0/0"
    [[nodiscard]] static auto derivePath(const HDNode& master, std::string_view path) -> Result<HDNode>;
};

} // namespace blockchain::wallet
