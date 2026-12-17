#pragma once

#include "blockcore/core/Types.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Address.hpp"
#include "blockcore/wallet/BIP32.hpp"

#include <string>
#include <vector>
#include <unordered_map>
#include <optional>
#include <mutex>

namespace std {
    template <>
    struct hash<blockchain::core::Address> {
        size_t operator()(const blockchain::core::Address& addr) const {
            const auto& pkh = addr.getHash();
            size_t res = 0;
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

    /// Initializes a new wallet by generating a new BIP39 mnemonic
    auto initializeNew() -> Result<void>;

    /// Initializes a wallet from an existing mnemonic (restore)
    auto initializeFromMnemonic(std::string_view mnemonic, std::string_view passphrase = "") -> Result<void>;

    /// Gets the wallet's mnemonic phrase (if not encrypted/locked)
    [[nodiscard]] auto getMnemonic() const -> std::string {
        std::lock_guard<std::recursive_mutex> lock(mutex_);
        return mnemonic_;
    }

    /// Loads the wallet from the specified file
    auto load(const std::string& filepath) -> Result<void>;

    /// Saves the wallet to the specified file
    auto save(const std::string& filepath) const -> Result<void>;

    /// Generates a new address (BIP44 for LEGACY, standalone for PQC)
    auto generateNewAddress(core::AddressType type = core::AddressType::LEGACY) -> Result<core::Address>;

    /// Returns a list of all derived addresses in the wallet
    [[nodiscard]] auto getAddresses() const -> std::vector<core::Address>;

    /// Checks if the wallet contains the specified address
    [[nodiscard]] auto hasAddress(const core::Address& address) const -> bool;

    /// Signs a message hash with the private key corresponding to the given address
    [[nodiscard]] auto sign(const core::Address& address, const Hash256& hash) const -> Result<ByteVec>;

    /// Gets the public key for a given address
    [[nodiscard]] auto getPublicKey(const core::Address& address) const -> Result<ByteVec>;

    /// Generate a Key Image for RingCT double-spend protection
    [[nodiscard]] auto generateKeyImage(const core::Address& address) const -> Result<KeyImage>;

    /// Generate a Ring Signature
    [[nodiscard]] auto generateRingSignature(const core::Address& address, 
                                             const Hash256& message_hash, 
                                             std::span<const ByteVec> ring_pubkeys, 
                                             std::size_t real_index) const -> Result<RingSignature>;

private:
    auto deriveKey(uint32_t index) const -> Result<HDNode>;

    std::string mnemonic_;
    ByteVec seed_;
    std::optional<HDNode> master_node_;
    uint32_t address_index_{0};

    // Cache of derived addresses to their derivation index (m/44'/0'/0'/0/index)
    std::unordered_map<core::Address, uint32_t> derived_keys_;
    
    // Standalone keys for algorithms that don't support HD derivation (like Dilithium)
    // Map of Address -> pair(PublicKey, PrivateKey)
    std::unordered_map<core::Address, std::pair<ByteVec, ByteVec>> standalone_keys_;

    mutable std::recursive_mutex mutex_;
};

} // namespace blockchain::wallet
