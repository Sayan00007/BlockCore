#include "blockcore/core/Address.hpp"
#include "blockcore/core/Base58.hpp"
#include "blockcore/core/Crypto.hpp"
#include <cstring>
#include <vector>

namespace blockchain::core {

namespace {
    // Prefix byte for BlockCoin (BXC) addresses ('B' prefix in Base58)
    constexpr std::uint8_t kAddressPrefix = 0x1B;
}

Address::Address(const PubKeyHash& pubkey_hash) : hash_(pubkey_hash) {}

auto Address::fromPublicKey(ByteSpan pubkey) -> Address {
    Hash256 full_hash = crypto::doubleSha256(pubkey);
    PubKeyHash pkh;
    std::memcpy(pkh.data(), full_hash.data(), pkh.size());
    return Address(pkh);
}

auto Address::fromString(std::string_view base58_str) -> Result<Address> {
    auto dec_res = decodeBase58Check(base58_str);
    if (!dec_res.has_value()) {
        return makeError(dec_res.error().code());
    }

    const auto& data = dec_res.value();
    if (data.size() != 21 || data[0] != kAddressPrefix) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid address prefix or length");
    }

    PubKeyHash pkh;
    std::memcpy(pkh.data(), data.data() + 1, 20);
    return Address(pkh);
}

auto Address::toString() const -> std::string {
    std::vector<std::uint8_t> payload;
    payload.reserve(21);
    payload.push_back(kAddressPrefix);
    payload.insert(payload.end(), reinterpret_cast<const std::uint8_t*>(hash_.data()), reinterpret_cast<const std::uint8_t*>(hash_.data() + hash_.size()));
    return encodeBase58Check(payload);
}

} // namespace blockchain::core
