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

namespace core = blockchain::core;

namespace {

auto hexEncode(const ByteVec& data) -> std::string {
    constexpr char kHexChars[] = "0123456789abcdef";
    std::string result;
    result.reserve(data.size() * 2);
    for (auto byte : data) {
        auto val = static_cast<std::uint8_t>(byte);
        result.push_back(kHexChars[val >> 4]);
        result.push_back(kHexChars[val & 0x0F]);
    }
    return result;
}

auto hexDecode(std::string_view hex) -> std::optional<ByteVec> {
    if (hex.size() % 2 != 0) return std::nullopt;
    ByteVec result;
    result.reserve(hex.size() / 2);
    
    auto hexVal = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
        if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
        return -1;
    };
    
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        int h = hexVal(hex[i]);
        int l = hexVal(hex[i+1]);
        if (h < 0 || l < 0) return std::nullopt;
        result.push_back(static_cast<Byte>((h << 4) | l));
    }
    return result;
}

} // namespace

auto Wallet::initializeNew() -> Result<void> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    ByteVec entropy(16); // 128-bit entropy = 12 words
    if (RAND_bytes(reinterpret_cast<unsigned char*>(entropy.data()), static_cast<int>(entropy.size())) != 1) {
        return makeError(ErrorCode::kSigningFailed, "Failed to generate randomness");
    }

    auto mnemonic_res = BIP39::generateMnemonic(entropy);
    if (!mnemonic_res) return std::unexpected(mnemonic_res.error());

    return initializeFromMnemonic(mnemonic_res.value());
}

auto Wallet::initializeFromMnemonic(std::string_view mnemonic, std::string_view passphrase) -> Result<void> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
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
    std::lock_guard<std::recursive_mutex> lock(mutex_);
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
        } else if (line.starts_with("pqc_key=")) {
            auto colon = line.find(':', 8);
            if (colon != std::string::npos) {
                auto pub_hex = line.substr(8, colon - 8);
                auto priv_hex = line.substr(colon + 1);
                auto pub = hexDecode(pub_hex);
                auto priv = hexDecode(priv_hex);
                if (pub && priv && !pub->empty() && !priv->empty()) {
                    core::Address addr = core::Address::fromPublicKey(*pub);
                    standalone_keys_[addr] = std::make_pair(std::move(*pub), std::move(*priv));
                }
            }
        }
    }

    if (!mnemonic.empty()) {
        auto res = initializeFromMnemonic(mnemonic);
        if (!res) return res;

        // Restore addresses up to saved_index
        for (uint32_t i = 0; i < saved_index; ++i) {
            auto addr_res = generateNewAddress(core::AddressType::LEGACY);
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
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::ofstream file(filepath, std::ios::trunc);
    if (!file.is_open()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Could not open wallet file for writing");
    }

    file << "# BlockCore HD Wallet file\n";
    file << "mnemonic=" << mnemonic_ << "\n";
    file << "index=" << address_index_ << "\n";
    
    for (const auto& [addr, keys] : standalone_keys_) {
        file << "pqc_key=" << hexEncode(keys.first) << ":" << hexEncode(keys.second) << "\n";
    }

    return {};
}

auto Wallet::deriveKey(uint32_t index) const -> Result<HDNode> {
    if (!master_node_) return makeError(ErrorCode::kNotFound, "Wallet not initialized");
    
    // BIP44 standard derivation path: m / purpose' / coin_type' / account' / change / address_index
    // m/44'/0'/0'/0/index
    std::string path = "m/44'/0'/0'/0/" + std::to_string(index);
    return BIP32::derivePath(master_node_.value(), path);
}

auto Wallet::generateNewAddress(core::AddressType type) -> Result<core::Address> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (type == core::AddressType::PQC) {
        auto keypair_res = core::crypto::generateKeyPair(core::crypto::SignatureScheme::DILITHIUM2);
        if (!keypair_res) return std::unexpected(keypair_res.error());
        
        auto& priv_key = keypair_res.value().first;
        auto& pub_key = keypair_res.value().second;
        
        core::Address addr = core::Address::fromPublicKey(pub_key);
        standalone_keys_[addr] = std::make_pair(pub_key, priv_key);
        return addr;
    }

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
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    std::vector<core::Address> addrs;
    addrs.reserve(derived_keys_.size() + standalone_keys_.size());
    for (const auto& [addr, _] : derived_keys_) {
        addrs.push_back(addr);
    }
    for (const auto& [addr, _] : standalone_keys_) {
        addrs.push_back(addr);
    }
    return addrs;
}

auto Wallet::hasAddress(const core::Address& address) const -> bool {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    if (derived_keys_.find(address) != derived_keys_.end()) return true;
    return standalone_keys_.find(address) != standalone_keys_.end();
}

auto Wallet::sign(const core::Address& address, const Hash256& hash) const -> Result<ByteVec> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto st_it = standalone_keys_.find(address);
    if (st_it != standalone_keys_.end()) {
        return core::crypto::sign(hash, st_it->second.second); // second is private_key
    }

    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return core::crypto::sign(hash, node_res.value().getPrefixedPrivateKey());
}

auto Wallet::getPublicKey(const core::Address& address) const -> Result<ByteVec> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto st_it = standalone_keys_.find(address);
    if (st_it != standalone_keys_.end()) {
        return st_it->second.first; // first is public_key
    }

    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return node_res.value().getPublicKey();
}

auto Wallet::generateKeyImage(const core::Address& address) const -> Result<KeyImage> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto st_it = standalone_keys_.find(address);
    if (st_it != standalone_keys_.end()) {
        return core::crypto::generateKeyImage(st_it->second.second);
    }

    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return core::crypto::generateKeyImage(node_res.value().getPrefixedPrivateKey());
}

auto Wallet::generateRingSignature(const core::Address& address, 
                                   const Hash256& message_hash, 
                                   std::span<const ByteVec> ring_pubkeys, 
                                   std::size_t real_index) const -> Result<RingSignature> {
    std::lock_guard<std::recursive_mutex> lock(mutex_);
    auto st_it = standalone_keys_.find(address);
    if (st_it != standalone_keys_.end()) {
        return core::crypto::generateRingSignature(message_hash, st_it->second.second, ring_pubkeys, real_index);
    }

    auto it = derived_keys_.find(address);
    if (it == derived_keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    auto node_res = deriveKey(it->second);
    if (!node_res) return std::unexpected(node_res.error());

    return core::crypto::generateRingSignature(message_hash, node_res.value().getPrefixedPrivateKey(), ring_pubkeys, real_index);
}

} // namespace blockchain::wallet
