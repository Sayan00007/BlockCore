#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Address.hpp"

#include <string>
#include <vector>
#include <unordered_map>

namespace std {
    template <>
    struct hash<blockchain::core::Address> {
        size_t operator()(const blockchain::core::Address& addr) const {
            const auto& pkh = addr.getHash();
            size_t res = 0;
            // Simple hash combining first 8 bytes
            for (size_t i = 0; i < 8 && i < pkh.size(); ++i) {
                res ^= (static_cast<size_t>(pkh[i]) << (i * 8));
            }
            return res;
        }
    };
}

namespace blockchain::wallet {

class Wallet {
public:
    /// Constructs an empty wallet
    Wallet() = default;

    /// Loads the wallet from the specified file
    auto load(const std::string& filepath) -> Result<void>;

    /// Saves the wallet to the specified file
    auto save(const std::string& filepath) const -> Result<void>;

    /// Generates a new key pair, adds it to the wallet, and returns the address
    auto generateNewAddress() -> Result<core::Address>;

    /// Returns a list of all addresses in the wallet
    [[nodiscard]] auto getAddresses() const -> std::vector<core::Address>;

    /// Checks if the wallet contains the specified address
    [[nodiscard]] auto hasAddress(const core::Address& address) const -> bool;

    /// Signs a message hash with the private key corresponding to the given address
    [[nodiscard]] auto sign(const core::Address& address, const Hash256& hash) const -> Result<ByteVec>;

    /// Gets the public key for a given address
    [[nodiscard]] auto getPublicKey(const core::Address& address) const -> Result<ByteVec>;

private:
    struct KeyPair {
        ByteVec private_key;
        ByteVec public_key;
    };

    std::unordered_map<core::Address, KeyPair> keys_;
};

} // namespace blockchain::wallet
