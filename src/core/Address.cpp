#include "blockcore/core/Address.hpp"
#include "blockcore/core/Base58.hpp"
#include "blockcore/core/Crypto.hpp"
#include <cstring>
#include <vector>

namespace blockchain::core {



Address::Address(const PubKeyHash& pubkey_hash, AddressType type) : hash_(pubkey_hash), type_(type) {}

auto Address::fromPublicKey(ByteSpan pubkey) -> Address {
    Hash256 full_hash = crypto::doubleSha256(pubkey);
    PubKeyHash pkh;
    std::memcpy(pkh.data(), full_hash.data(), pkh.size());
    
    AddressType type = AddressType::LEGACY;
    if (!pubkey.empty() && pubkey[0] == static_cast<std::byte>(crypto::SignatureScheme::DILITHIUM2)) {
        type = AddressType::PQC;
    }
    
    return Address(pkh, type);
}

auto Address::fromString(std::string_view base58_str) -> Result<Address> {
    auto dec_res = decodeBase58Check(base58_str);
    if (!dec_res.has_value()) {
        return makeError(dec_res.error().code());
    }

    const auto& data = dec_res.value();
    if (data.size() != 21) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid address length");
    }
    
    uint8_t prefix = data[0];
    if (prefix != static_cast<uint8_t>(AddressType::LEGACY) && 
        prefix != static_cast<uint8_t>(AddressType::PQC)) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid address prefix");
    }

    PubKeyHash pkh;
    std::memcpy(pkh.data(), data.data() + 1, 20);
    return Address(pkh, static_cast<AddressType>(prefix));
}

auto Address::toString() const -> std::string {
    std::vector<std::uint8_t> payload;
    payload.reserve(21);
    payload.push_back(static_cast<std::uint8_t>(type_));
    payload.insert(payload.end(), reinterpret_cast<const std::uint8_t*>(hash_.data()), reinterpret_cast<const std::uint8_t*>(hash_.data() + hash_.size()));
    return encodeBase58Check(payload);
}

} // namespace blockchain::core
