#include "blockcore/wallet/Wallet.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Base58.hpp"

#include <fstream>
#include <iomanip>
#include <sstream>

namespace blockchain::wallet {

namespace {

auto bytesToHex(ByteSpan bytes) -> std::string {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (auto b : bytes) {
        oss << std::setw(2) << static_cast<int>(b);
    }
    return oss.str();
}

auto hexToBytes(std::string_view hex) -> ByteVec {
    ByteVec bytes;
    if (hex.size() % 2 != 0) return bytes;
    bytes.reserve(hex.size() / 2);
    for (std::size_t i = 0; i < hex.size(); i += 2) {
        std::string byteString(hex.substr(i, 2));
        auto byte = static_cast<std::uint8_t>(std::stoul(byteString, nullptr, 16));
        bytes.push_back(static_cast<std::byte>(byte));
    }
    return bytes;
}

} // namespace

auto Wallet::load(const std::string& filepath) -> Result<void> {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        return makeError(ErrorCode::kStorageReadFailed, "Could not open wallet file");
    }

    std::string line;
    while (std::getline(file, line)) {
        if (line.empty() || line[0] == '#') continue;

        // Line is hex private key
        ByteVec priv_key = hexToBytes(line);
        if (priv_key.size() != 32) continue; // Invalid key

        auto pub_key_res = core::crypto::derivePublicKey(priv_key);
        if (!pub_key_res.has_value()) continue; // Derivation failed

        core::Address addr = core::Address::fromPublicKey(pub_key_res.value());
        keys_[addr] = {std::move(priv_key), pub_key_res.value()};
    }

    return {};
}

auto Wallet::save(const std::string& filepath) const -> Result<void> {
    std::ofstream file(filepath, std::ios::trunc);
    if (!file.is_open()) {
        return makeError(ErrorCode::kStorageWriteFailed, "Could not open wallet file for writing");
    }

    file << "# BlockCore Wallet file" << "\n";
    file << "# Contains hex-encoded private keys" << "\n";

    for (const auto& [addr, keypair] : keys_) {
        file << bytesToHex(keypair.private_key) << "\n";
    }

    return {};
}

auto Wallet::generateNewAddress() -> Result<core::Address> {
    auto pair_res = core::crypto::generateKeyPair();
    if (!pair_res.has_value()) {
        return makeError(pair_res.error().code(), "Failed to generate key pair");
    }

    auto& [priv, pub] = pair_res.value();
    core::Address addr = core::Address::fromPublicKey(pub);
    keys_[addr] = {std::move(priv), std::move(pub)};
    return addr;
}

auto Wallet::getAddresses() const -> std::vector<core::Address> {
    std::vector<core::Address> addrs;
    addrs.reserve(keys_.size());
    for (const auto& [addr, _] : keys_) {
        addrs.push_back(addr);
    }
    return addrs;
}

auto Wallet::hasAddress(const core::Address& address) const -> bool {
    return keys_.find(address) != keys_.end();
}

auto Wallet::sign(const core::Address& address, const Hash256& hash) const -> Result<ByteVec> {
    auto it = keys_.find(address);
    if (it == keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    return core::crypto::sign(hash, it->second.private_key);
}

auto Wallet::getPublicKey(const core::Address& address) const -> Result<ByteVec> {
    auto it = keys_.find(address);
    if (it == keys_.end()) {
        return makeError(ErrorCode::kNotFound, "Address not found in wallet");
    }

    return it->second.public_key;
}

} // namespace blockchain::wallet
