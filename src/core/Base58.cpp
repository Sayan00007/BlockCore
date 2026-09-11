#include "blockcore/core/Base58.hpp"
#include "blockcore/core/Crypto.hpp"
#include <algorithm>
#include <cstdint>
#include <vector>

namespace blockchain::core {

namespace {

constexpr const char* pszBase58 = "123456789ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz";
constexpr int8_t mapBase58[256] = {
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1, 0, 1, 2, 3, 4, 5, 6,  7, 8,-1,-1,-1,-1,-1,-1,
    -1, 9,10,11,12,13,14,15, 16,-1,17,18,19,20,21,-1,
    22,23,24,25,26,27,28,29, 30,31,32,-1,-1,-1,-1,-1,
    -1,33,34,35,36,37,38,39, 40,41,42,43,-1,44,45,46,
    47,48,49,50,51,52,53,54, 55,56,57,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
    -1,-1,-1,-1,-1,-1,-1,-1, -1,-1,-1,-1,-1,-1,-1,-1,
};

} // namespace

auto encodeBase58(std::span<const std::uint8_t> data) -> std::string {
    std::size_t zeroes = 0;
    while (zeroes < data.size() && data[zeroes] == 0) {
        zeroes++;
    }

    std::vector<std::uint8_t> b58((data.size() - zeroes) * 138 / 100 + 1);
    std::size_t length = 0;

    for (std::size_t i = zeroes; i < data.size(); i++) {
        std::uint32_t carry = data[i];
        std::size_t j = 0;
        for (std::vector<std::uint8_t>::reverse_iterator it = b58.rbegin(); (carry != 0 || j < length) && (it != b58.rend()); ++it, ++j) {
            carry += static_cast<std::uint32_t>(256U * (*it));
            *it = static_cast<std::uint8_t>(carry % 58);
            carry /= 58;
        }
        length = j;
    }

    auto it = b58.begin() + static_cast<std::ptrdiff_t>(b58.size() - length);
    while (it != b58.end() && *it == 0)
        it++;

    std::string str;
    str.reserve(zeroes + static_cast<std::size_t>(b58.end() - it));
    str.assign(zeroes, '1');
    while (it != b58.end())
        str += pszBase58[*(it++)];

    return str;
}

auto decodeBase58(std::string_view str) -> Result<std::vector<std::uint8_t>> {
    std::size_t zeroes = 0;
    while (zeroes < str.size() && str[zeroes] == '1') {
        zeroes++;
    }

    std::vector<std::uint8_t> b256(str.size() * 733 / 1000 + 1);
    std::size_t length = 0;

    for (std::size_t i = zeroes; i < str.size(); i++) {
        int carry = mapBase58[static_cast<std::uint8_t>(str[i])];
        if (carry == -1) return makeError(ErrorCode::kInvalidArgument);
        std::size_t j = 0;
        for (std::vector<std::uint8_t>::reverse_iterator it = b256.rbegin(); (carry != 0 || j < length) && (it != b256.rend()); ++it, ++j) {
            carry += static_cast<int>(58U * (*it));
            *it = static_cast<std::uint8_t>(carry % 256);
            carry /= 256;
        }
        length = j;
    }

    auto it = b256.begin() + static_cast<std::ptrdiff_t>(b256.size() - length);
    while (it != b256.end() && *it == 0)
        it++;

    std::vector<std::uint8_t> vch(zeroes, 0x00);
    vch.insert(vch.end(), it, b256.end());
    return vch;
}

auto encodeBase58Check(std::span<const std::uint8_t> data) -> std::string {
    std::vector<std::uint8_t> vch(data.begin(), data.end());
    ByteSpan bspan(reinterpret_cast<const std::byte*>(data.data()), data.size());
    Hash256 hash = crypto::doubleSha256(bspan);
    const auto* hash_ptr = reinterpret_cast<const std::uint8_t*>(hash.data());
    vch.insert(vch.end(), hash_ptr, hash_ptr + 4);
    return encodeBase58(vch);
}

auto decodeBase58Check(std::string_view str) -> Result<std::vector<std::uint8_t>> {
    auto result = decodeBase58(str);
    if (!result.has_value()) return result;

    std::vector<std::uint8_t>& vchRet = result.value();
    if (vchRet.size() < 4) {
        return makeError(ErrorCode::kInvalidArgument);
    }

    std::vector<std::uint8_t> data(vchRet.begin(), vchRet.end() - 4);
    ByteSpan bspan(reinterpret_cast<const std::byte*>(data.data()), data.size());
    Hash256 hash = crypto::doubleSha256(bspan);
    const auto* hash_ptr = reinterpret_cast<const std::uint8_t*>(hash.data());
    if (std::memcmp(hash_ptr, vchRet.data() + vchRet.size() - 4, 4) != 0) {
        return makeError(ErrorCode::kInvalidSignature); // checksum mismatch
    }

    return data;
}

} // namespace blockchain::core
