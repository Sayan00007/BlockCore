#include "blockcore/wallet/BIP39.hpp"
#include "BIP39Wordlist.hpp"
#include "blockcore/core/Crypto.hpp"

#include <openssl/evp.h>
#include <openssl/sha.h>
#include <openssl/crypto.h>

#include <sstream>
#include <iomanip>
#include <algorithm>

namespace blockchain::wallet {

auto BIP39::generateMnemonic(ByteSpan entropy) -> Result<std::string> {
    if (entropy.size() < 16 || entropy.size() > 32 || entropy.size() % 4 != 0) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid entropy length");
    }

    // 1. Calculate SHA256 of entropy
    auto hash = core::crypto::sha256(entropy);

    // 2. The number of bits of checksum is entropy_len(bytes) * 8 / 32 = entropy_len(bytes) / 4
    std::size_t checksum_bits = entropy.size() / 4;

    // 3. Construct a bit array containing entropy + checksum
    std::vector<bool> bits;
    bits.reserve(entropy.size() * 8 + checksum_bits);
    for (auto b : entropy) {
        for (int i = 7; i >= 0; --i) {
            bits.push_back((static_cast<std::uint8_t>(b) >> i) & 1);
        }
    }
    for (std::size_t i = 0; i < checksum_bits; ++i) {
        bits.push_back((static_cast<std::uint8_t>(hash[0]) >> (7 - i)) & 1);
    }

    // 4. Split bits into 11-bit chunks, map to words
    std::string mnemonic;
    for (std::size_t i = 0; i < bits.size(); i += 11) {
        std::size_t index = 0;
        for (std::size_t j = 0; j < 11; ++j) {
            if (bits[i + j]) {
                index |= (1ULL << (10 - j));
            }
        }
        mnemonic += kBIP39Wordlist[index];
        if (i + 11 < bits.size()) {
            mnemonic += " ";
        }
    }

    return mnemonic;
}

auto BIP39::mnemonicToSeed(std::string_view mnemonic, std::string_view passphrase) -> Result<ByteVec> {
    if (!validateMnemonic(mnemonic)) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid mnemonic phrase");
    }

    std::string salt = "mnemonic" + std::string(passphrase);
    ByteVec seed(64);

    // PBKDF2 with HMAC-SHA512
    if (PKCS5_PBKDF2_HMAC(mnemonic.data(), static_cast<int>(mnemonic.size()),
                          reinterpret_cast<const unsigned char*>(salt.data()), static_cast<int>(salt.size()),
                          2048, EVP_sha512(), 64, reinterpret_cast<unsigned char*>(seed.data())) != 1) {
        return makeError(ErrorCode::kSigningFailed, "PBKDF2 failed");
    }

    return seed;
}

auto BIP39::validateMnemonic(std::string_view mnemonic) -> bool {
    // In a full implementation, this should convert words back to bits and check the checksum.
    // For now, we just ensure it has 12, 15, 18, 21, or 24 valid words.
    std::size_t word_count = 0;
    std::string_view remaining = mnemonic;
    while (!remaining.empty()) {
        auto space = remaining.find(' ');
        std::string_view word = remaining.substr(0, space);
        bool found = false;
        for (const auto& w : kBIP39Wordlist) {
            if (w == word) {
                found = true;
                break;
            }
        }
        if (!found) return false;
        word_count++;
        if (space == std::string_view::npos) break;
        remaining = remaining.substr(space + 1);
    }
    return word_count >= 12 && word_count <= 24 && word_count % 3 == 0;
}

} // namespace blockchain::wallet
