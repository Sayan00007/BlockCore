#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"

#include <string>
#include <vector>
#include <span>
#include <string_view>

namespace blockchain::wallet {

class BIP39 {
public:
    /// Generate a new mnemonic from a given entropy.
    /// Entropy length must be between 16 and 32 bytes and a multiple of 4.
    [[nodiscard]] static auto generateMnemonic(ByteSpan entropy) -> Result<std::string>;

    /// Convert a mnemonic phrase to a 64-byte seed, with an optional passphrase.
    [[nodiscard]] static auto mnemonicToSeed(std::string_view mnemonic, std::string_view passphrase = "") -> Result<ByteVec>;

    /// Validate a given mnemonic phrase
    [[nodiscard]] static auto validateMnemonic(std::string_view mnemonic) -> bool;
};

} // namespace blockchain::wallet
