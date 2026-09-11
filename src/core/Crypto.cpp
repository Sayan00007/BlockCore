// ==============================================================================
// BlockCore — Cryptographic Primitives (OpenSSL 3.x EVP Implementation)
// ==============================================================================

#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Result.hpp"
#include "blockcore/core/Types.hpp"

#include <openssl/core_names.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/param_build.h>
#include <openssl/rand.h>

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace blockchain::core::crypto {

// ==============================================================================
// RAII Helpers for OpenSSL Resources
// ==============================================================================

namespace {

struct EvpMdCtxDeleter {
    void operator()(EVP_MD_CTX* ctx) const noexcept {
        if (ctx) EVP_MD_CTX_free(ctx);
    }
};
using EvpMdCtxPtr = std::unique_ptr<EVP_MD_CTX, EvpMdCtxDeleter>;

struct EvpPkeyDeleter {
    void operator()(EVP_PKEY* key) const noexcept {
        if (key) EVP_PKEY_free(key);
    }
};
using EvpPkeyPtr = std::unique_ptr<EVP_PKEY, EvpPkeyDeleter>;

struct EvpPkeyCtxDeleter {
    void operator()(EVP_PKEY_CTX* ctx) const noexcept {
        if (ctx) EVP_PKEY_CTX_free(ctx);
    }
};
using EvpPkeyCtxPtr = std::unique_ptr<EVP_PKEY_CTX, EvpPkeyCtxDeleter>;

struct OsslParamBldDeleter {
    void operator()(OSSL_PARAM_BLD* bld) const noexcept {
        if (bld) OSSL_PARAM_BLD_free(bld);
    }
};
using OsslParamBldPtr = std::unique_ptr<OSSL_PARAM_BLD, OsslParamBldDeleter>;

struct OsslParamDeleter {
    void operator()(OSSL_PARAM* params) const noexcept {
        if (params) OSSL_PARAM_free(params);
    }
};
using OsslParamPtr = std::unique_ptr<OSSL_PARAM, OsslParamDeleter>;

struct BnDeleter {
    void operator()(BIGNUM* bn) const noexcept {
        if (bn) BN_free(bn);
    }
};
using BnPtr = std::unique_ptr<BIGNUM, BnDeleter>;

/// Hex lookup table for fast byte-to-hex conversion
constexpr char kHexChars[] = "0123456789abcdef";

}  // namespace

// ==============================================================================
// SHA-256 Hashing
// ==============================================================================

auto sha256(ByteSpan data) -> Hash256 {
    Hash256 result{};
    unsigned int len = 0;

    EvpMdCtxPtr ctx(EVP_MD_CTX_new());
    if (!ctx) return result;

    if (EVP_DigestInit_ex(ctx.get(), EVP_sha256(), nullptr) != 1) return result;
    if (EVP_DigestUpdate(ctx.get(), data.data(), data.size()) != 1) return result;
    if (EVP_DigestFinal_ex(ctx.get(), reinterpret_cast<unsigned char*>(result.data()), &len) != 1) {
        return Hash256{};
    }

    return result;
}

auto doubleSha256(ByteSpan data) -> Hash256 {
    Hash256 first = sha256(data);
    return sha256(ByteSpan{first.data(), first.size()});
}

// ==============================================================================
// Sha256Hasher — Incremental/Streaming SHA-256
// ==============================================================================

struct Sha256Hasher::Impl {
    EVP_MD_CTX* ctx{nullptr};
    bool finalized{false};

    Impl() : ctx(EVP_MD_CTX_new()) {
        if (ctx) {
            EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
        }
    }

    ~Impl() {
        if (ctx) {
            EVP_MD_CTX_free(ctx);
        }
    }

    Impl(const Impl&) = delete;
    Impl& operator=(const Impl&) = delete;

    Impl(Impl&& other) noexcept : ctx(other.ctx), finalized(other.finalized) {
        other.ctx = nullptr;
        other.finalized = true;
    }

    Impl& operator=(Impl&& other) noexcept {
        if (this != &other) {
            if (ctx) EVP_MD_CTX_free(ctx);
            ctx = other.ctx;
            finalized = other.finalized;
            other.ctx = nullptr;
            other.finalized = true;
        }
        return *this;
    }
};

Sha256Hasher::Sha256Hasher() : impl_(std::make_unique<Impl>()) {}
Sha256Hasher::~Sha256Hasher() = default;

Sha256Hasher::Sha256Hasher(Sha256Hasher&&) noexcept = default;
Sha256Hasher& Sha256Hasher::operator=(Sha256Hasher&&) noexcept = default;

void Sha256Hasher::update(ByteSpan data) {
    if (impl_ && impl_->ctx && !impl_->finalized) {
        EVP_DigestUpdate(impl_->ctx, data.data(), data.size());
    }
}

auto Sha256Hasher::finalize() -> Hash256 {
    Hash256 result{};
    if (impl_ && impl_->ctx && !impl_->finalized) {
        unsigned int len = 0;
        EVP_DigestFinal_ex(impl_->ctx, reinterpret_cast<unsigned char*>(result.data()), &len);
        impl_->finalized = true;
    }
    return result;
}

void Sha256Hasher::reset() {
    if (impl_ && impl_->ctx) {
        EVP_DigestInit_ex(impl_->ctx, EVP_sha256(), nullptr);
        impl_->finalized = false;
    }
}

// ==============================================================================
// ECDSA — Key Import Helpers (OpenSSL 3.x EVP)
// ==============================================================================

namespace {

/// Build an EVP_PKEY from a raw public key (compressed or uncompressed) for secp256k1
auto importPublicKey(ByteSpan public_key) -> EvpPkeyPtr {
    OsslParamBldPtr bld(OSSL_PARAM_BLD_new());
    if (!bld) return nullptr;

    if (!OSSL_PARAM_BLD_push_utf8_string(bld.get(), OSSL_PKEY_PARAM_GROUP_NAME,
                                          "secp256k1", 0)) {
        return nullptr;
    }
    if (!OSSL_PARAM_BLD_push_octet_string(bld.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                           public_key.data(), public_key.size())) {
        return nullptr;
    }

    OsslParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
    if (!params) return nullptr;

    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr);
    if (!pctx) return nullptr;
    EvpPkeyCtxPtr pctx_guard(pctx);

    if (EVP_PKEY_fromdata_init(pctx) <= 0) return nullptr;

    EVP_PKEY* pkey = nullptr;
    if (EVP_PKEY_fromdata(pctx, &pkey, EVP_PKEY_PUBLIC_KEY, params.get()) <= 0) {
        return nullptr;
    }

    return EvpPkeyPtr(pkey);
}

/// Build an EVP_PKEY from a raw 32-byte private key for secp256k1
auto importPrivateKey(ByteSpan private_key) -> EvpPkeyPtr {
    if (private_key.size() != 32) return nullptr;

    BnPtr priv_bn(BN_bin2bn(reinterpret_cast<const unsigned char*>(private_key.data()),
                             static_cast<int>(private_key.size()), nullptr));
    if (!priv_bn) return nullptr;

    OsslParamBldPtr bld(OSSL_PARAM_BLD_new());
    if (!bld) return nullptr;

    if (!OSSL_PARAM_BLD_push_utf8_string(bld.get(), OSSL_PKEY_PARAM_GROUP_NAME,
                                          "secp256k1", 0)) {
        return nullptr;
    }
    if (!OSSL_PARAM_BLD_push_BN(bld.get(), OSSL_PKEY_PARAM_PRIV_KEY, priv_bn.get())) {
        return nullptr;
    }

    OsslParamPtr params(OSSL_PARAM_BLD_to_param(bld.get()));
    if (!params) return nullptr;

    EVP_PKEY_CTX* pctx = EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr);
    if (!pctx) return nullptr;
    EvpPkeyCtxPtr pctx_guard(pctx);

    if (EVP_PKEY_fromdata_init(pctx) <= 0) return nullptr;

    EVP_PKEY* pkey = nullptr;
    if (EVP_PKEY_fromdata(pctx, &pkey, EVP_PKEY_KEYPAIR, params.get()) <= 0) {
        return nullptr;
    }

    return EvpPkeyPtr(pkey);
}

}  // namespace

// ==============================================================================
// ECDSA Digital Signatures (secp256k1)
// ==============================================================================

auto verifySignature(const Hash256& message_hash,
                     ByteSpan signature,
                     ByteSpan public_key) -> bool {
    auto pkey = importPublicKey(public_key);
    if (!pkey) return false;

    EvpMdCtxPtr md_ctx(EVP_MD_CTX_new());
    if (!md_ctx) return false;

    // Use raw signature verification (no digest — we already have the hash)
    if (EVP_DigestVerifyInit(md_ctx.get(), nullptr, nullptr, nullptr, pkey.get()) <= 0) {
        return false;
    }

    int result = EVP_DigestVerify(
        md_ctx.get(),
        reinterpret_cast<const unsigned char*>(signature.data()), signature.size(),
        reinterpret_cast<const unsigned char*>(message_hash.data()), message_hash.size()
    );

    return result == 1;
}

auto sign(const Hash256& message_hash,
          ByteSpan private_key) -> Result<ByteVec> {
    auto pkey = importPrivateKey(private_key);
    if (!pkey) {
        return makeError(ErrorCode::kSigningFailed, "Failed to import private key");
    }

    EvpMdCtxPtr md_ctx(EVP_MD_CTX_new());
    if (!md_ctx) {
        return makeError(ErrorCode::kSigningFailed, "Failed to create MD context");
    }

    // Use raw signature (no digest — we already have the hash)
    if (EVP_DigestSignInit(md_ctx.get(), nullptr, nullptr, nullptr, pkey.get()) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to init signing");
    }

    // Determine required signature size
    std::size_t sig_len = 0;
    if (EVP_DigestSign(md_ctx.get(), nullptr, &sig_len,
                       reinterpret_cast<const unsigned char*>(message_hash.data()),
                       message_hash.size()) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to determine signature size");
    }

    ByteVec sig(sig_len);
    if (EVP_DigestSign(md_ctx.get(),
                       reinterpret_cast<unsigned char*>(sig.data()), &sig_len,
                       reinterpret_cast<const unsigned char*>(message_hash.data()),
                       message_hash.size()) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to produce signature");
    }

    sig.resize(sig_len);  // Actual DER-encoded size may be smaller than max
    return sig;
}

auto derivePublicKey(ByteSpan private_key) -> Result<ByteVec> {
    auto pkey = importPrivateKey(private_key);
    if (!pkey) {
        return makeError(ErrorCode::kSigningFailed, "Failed to import private key for derivation");
    }

    std::size_t pub_len = 0;
    if (EVP_PKEY_get_octet_string_param(pkey.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                        nullptr, 0, &pub_len) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to determine public key size");
    }

    ByteVec pub_key(pub_len);
    if (EVP_PKEY_get_octet_string_param(pkey.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                        reinterpret_cast<unsigned char*>(pub_key.data()),
                                        pub_len, &pub_len) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to extract public key");
    }

    pub_key.resize(pub_len);

    if (pub_key.size() == 33) {
        return pub_key;
    }

    if (pub_key.size() == 65) {
        ByteVec compressed(33);
        auto y_last = static_cast<std::uint8_t>(pub_key[64]);
        compressed[0] = static_cast<Byte>((y_last & 1) ? 0x03 : 0x02);
        std::memcpy(compressed.data() + 1, pub_key.data() + 1, 32);
        return compressed;
    }

    return pub_key;
}

auto generateKeyPair() -> Result<std::pair<ByteVec, ByteVec>> {
    // Create key generation context for secp256k1
    EvpPkeyCtxPtr ctx(EVP_PKEY_CTX_new_from_name(nullptr, "EC", nullptr));
    if (!ctx) {
        return makeError(ErrorCode::kSigningFailed, "Failed to create keygen context");
    }

    if (EVP_PKEY_keygen_init(ctx.get()) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to init keygen");
    }

    // Set the curve to secp256k1
    OSSL_PARAM params[] = {
        OSSL_PARAM_construct_utf8_string(OSSL_PKEY_PARAM_GROUP_NAME,
                                          const_cast<char*>("secp256k1"), 0),
        OSSL_PARAM_construct_end()
    };

    if (EVP_PKEY_CTX_set_params(ctx.get(), params) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Failed to set curve params");
    }

    EVP_PKEY* raw_key = nullptr;
    if (EVP_PKEY_generate(ctx.get(), &raw_key) <= 0) {
        return makeError(ErrorCode::kSigningFailed, "Key generation failed");
    }
    EvpPkeyPtr pkey(raw_key);

    // Extract private key (32 bytes)
    BIGNUM* priv_bn = nullptr;
    if (!EVP_PKEY_get_bn_param(pkey.get(), OSSL_PKEY_PARAM_PRIV_KEY, &priv_bn)) {
        return makeError(ErrorCode::kSigningFailed, "Failed to extract private key");
    }
    BnPtr priv_guard(priv_bn);

    ByteVec private_key_bytes(32, Byte{0});
    int bn_len = BN_num_bytes(priv_bn);
    // Pad with leading zeros if needed (BN_bn2bin writes big-endian, MSB first)
    BN_bn2bin(priv_bn,
              reinterpret_cast<unsigned char*>(private_key_bytes.data()) + (32 - bn_len));

    // Extract compressed public key
    std::size_t pub_len = 0;
    if (!EVP_PKEY_get_octet_string_param(pkey.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                          nullptr, 0, &pub_len)) {
        return makeError(ErrorCode::kSigningFailed, "Failed to get public key size");
    }

    // Get the uncompressed key first, then we'll compress
    ByteVec pub_key_uncompressed(pub_len);
    if (!EVP_PKEY_get_octet_string_param(pkey.get(), OSSL_PKEY_PARAM_PUB_KEY,
                                          reinterpret_cast<unsigned char*>(pub_key_uncompressed.data()),
                                          pub_len, &pub_len)) {
        return makeError(ErrorCode::kSigningFailed, "Failed to extract public key");
    }
    pub_key_uncompressed.resize(pub_len);

    // If the key is already compressed (33 bytes), use it directly
    if (pub_key_uncompressed.size() == 33) {
        return std::make_pair(std::move(private_key_bytes), std::move(pub_key_uncompressed));
    }

    // If uncompressed (65 bytes: 0x04 + 32 X + 32 Y), compress it
    if (pub_key_uncompressed.size() == 65) {
        ByteVec compressed(33);
        // Prefix: 0x02 if Y is even, 0x03 if Y is odd
        auto y_last = static_cast<std::uint8_t>(pub_key_uncompressed[64]);
        compressed[0] = static_cast<Byte>((y_last & 1) ? 0x03 : 0x02);
        std::memcpy(compressed.data() + 1, pub_key_uncompressed.data() + 1, 32);
        return std::make_pair(std::move(private_key_bytes), std::move(compressed));
    }

    // Unexpected key format
    return std::make_pair(std::move(private_key_bytes), std::move(pub_key_uncompressed));
}

// ==============================================================================
// Hash Utilities
// ==============================================================================

auto hashToHex(const Hash256& hash) -> std::string {
    std::string result;
    result.reserve(kHashSize * 2);
    for (const auto byte : hash) {
        const auto val = static_cast<std::uint8_t>(byte);
        result.push_back(kHexChars[val >> 4]);
        result.push_back(kHexChars[val & 0x0F]);
    }
    return result;
}

auto hexToHash(std::string_view hex) -> Result<Hash256> {
    if (hex.size() != kHashSize * 2) {
        return makeError(ErrorCode::kInvalidArgument,
                         "Hex string must be exactly 64 characters, got " +
                         std::to_string(hex.size()));
    }

    Hash256 result{};
    for (std::size_t i = 0; i < kHashSize; ++i) {
        auto high = hex[i * 2];
        auto low  = hex[i * 2 + 1];

        auto hexVal = [](char c) -> int {
            if (c >= '0' && c <= '9') return c - '0';
            if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
            if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
            return -1;
        };

        int h = hexVal(high);
        int l = hexVal(low);
        if (h < 0 || l < 0) {
            return makeError(ErrorCode::kInvalidArgument,
                             "Invalid hex character in hash string");
        }

        result[i] = static_cast<Byte>((h << 4) | l);
    }

    return result;
}

auto meetsDifficulty(const Hash256& hash, DifficultyTarget target) noexcept -> bool {
    Hash256 expanded = expandTarget(target);

    // Compare hash against target: hash must be <= target
    // Compare bytes from most significant (index 0) to least significant
    for (std::size_t i = 0; i < kHashSize; ++i) {
        auto h = static_cast<std::uint8_t>(hash[i]);
        auto t = static_cast<std::uint8_t>(expanded[i]);
        if (h < t) return true;
        if (h > t) return false;
    }
    return true;  // Equal
}

auto expandTarget(DifficultyTarget compact) -> Hash256 {
    // Bitcoin compact target format:
    // Byte 3 (high byte) = exponent
    // Bytes 0-2 = mantissa (3 bytes, big-endian in the compact representation)
    //
    // target = mantissa × 2^(8 * (exponent - 3))

    Hash256 target{};

    std::uint32_t exponent = (compact >> 24) & 0xFF;
    std::uint32_t mantissa = compact & 0x007FFFFF;

    // Negative flag (bit 23 of mantissa) — if set, target is negative (invalid for us)
    if (compact & 0x00800000) {
        return target;  // Return zero hash (impossible target)
    }

    // Handle small exponents where mantissa overlaps
    if (exponent <= 3) {
        mantissa >>= (8 * (3 - exponent));
        target[0] = static_cast<Byte>((mantissa >> 0) & 0xFF);
        return target;
    }

    // Place the 3-byte mantissa at the right position
    std::size_t pos = exponent - 3;
    if (pos + 2 < kHashSize) {
        // Big-endian mantissa bytes placed at position [pos, pos+1, pos+2] from the END
        // But our Hash256 is stored with index 0 as MSB
        std::size_t idx = kHashSize - pos - 3;
        target[idx]     = static_cast<Byte>((mantissa >> 16) & 0xFF);
        target[idx + 1] = static_cast<Byte>((mantissa >> 8) & 0xFF);
        target[idx + 2] = static_cast<Byte>((mantissa >> 0) & 0xFF);
    }

    return target;
}

}  // namespace blockchain::core::crypto
