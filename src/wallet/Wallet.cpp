#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/wallet/BIP39.hpp"
#include "blockcore/wallet/BIP32.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Base58.hpp"

#include <openssl/rand.h>
#include <fstream>
#include <iomanip>
#include <sstream>

namespace blockchain::wallet {

auto Wallet::initializeNew() -> Result<void> {
    ByteVec entropy(16); // 128-bit entropy = 12 words
    if (RAND_bytes(reinterpret_cast<unsigned char*>(entropy.data()), static_cast<int>(entropy.size())) != 1) {
        return makeError(ErrorCode::kSigningFailed, "Failed to generate randomness");
    }

    auto mnemonic_res = BIP39::generateMnemonic(entropy);
    if (!mnemonic_res) return std::unexpected(mnemonic_res.error());

    return initializeFromMnemonic(mnemonic_res.value());
}

auto Wallet::initializeFromMnemonic(std::string_view mnemonic, std::string_view passphrase) -> Result<void> {
    auto seed_res = BIP39::mnemonicToSeed(mnemonic, passphrase);
    if (!seed_res) return std::unexpected(seed_res.error());

    auto master_res = BIP32::deriveMasterNode(seed_res.value());
    if (!master_res) return std::unexpected(master_res.error());

    mnemonic_ = std::string(mnemonic);
    seed_ = seed_res.value();
    master_node_ = master_res.value();
    address_index_ = 0;
    derived_keys_.clear();

    return {};
}

auto Wallet::load(const std::string& filepath) -> Result<void> {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        return makeError(ErrorCode::kStorageReadFailed, "Could not open wallet file");
    }

    std::string line;
    std::string mnemonic;
    uint32_t saved_index = 0;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;
        if (line.starts_with("mnemonic=")) {
            mnemonic = line.substr(9);
        } else if (line.starts_with("index=")) {
            saved_index = std::stoul(line.substr(6));
        }
    }

    if (!mnemonic.empty()) {
        auto res = initializeFromMnemonic(mnemonic);
        if (!res) return res;

        // Restore addresses up to saved_index
        for (uint32_t i = 0; i < saved_index; ++i) {
            auto addr_res = generateNewAddress();
            if (!addr_res) return std::unexpected(addr_res.error());
        }
    } else {
        // If file is empty or missing mnemonic, initialize a new one
        auto res = initializeNew();
        if (!res) return res;
    }

    return {};
}

auto Wallet::save(const std::string& filepath) const -> Result<void> {
    std::ofstream file(filepath, std::ios::trunc);
    if (!file.is_open()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Could not open wallet file for writing");
    }

    file << "# BlockCore HD Wallet file\n";
    file << "mnemonic=" << mnemonic_ << "\n";
    file << "index=" << address_index_ << "\n";

    return {};
}

auto Wallet::deriveKey(uint32_t index) const -> Result<HDNode> {
    if (!master_node_) return makeError(ErrorCode::kNotFound, "Wallet not initialized");
    
    // BIP44 standard derivation path: m / purpose' / coin_type' / account' / change / address_index
    // m/44'/0'/0'/0/index
    std::string path = "m/44'/0'/0'/0/" + std::to_string(index);
    return BIP32::derivePath(master_node_.value(), path);
}

auto Wallet::generateNewAddress() -> Result<core::Address> {
    auto node_res = deriveKey(address_index_);
    if (!node_res) return std::unexpected(node_res.error());

    auto pub_res = node_res.value().getPublicKey();
    if (!pub_res) return std::unexpected(pub_res.error());

    core::Address addr = core::Address::fromPublicKey(pub_res.value());
    derived_keys_[addr] = address_index_;
    address_index_++;

    return addr;
}

auto Wallet::getAddresses() const -> std::vector<core::Address> {
    std::vector<core::Address> addrs;
    addrs.reserve(derived_keys_.size());
    for (const auto& [addr, _] : derived_keys_) {
        addrs.push_back(addr);
    }
    return addrs;
}

auto Wallet::hasAddress(const core::Address& address) const -> bool {
    return derived_keys_.find(address) != derived_keys_.end();
}

auto Wallet::sign(const core::Address& address, const Hash256& hash) const -> Result<ByteVec> {
    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return core::crypto::sign(hash, node_res.value().private_key);
}

auto Wallet::getPublicKey(const core::Address& address) const -> Result<ByteVec> {
    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return node_res.value().getPublicKey();
}

} // namespace blockchain::wallet
