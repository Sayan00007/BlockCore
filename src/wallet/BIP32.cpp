#include "blockcore/wallet/BIP32.hpp"
#include "blockcore/core/Crypto.hpp"

#include <openssl/hmac.h>
#include <openssl/evp.h>
#include <openssl/bn.h>

#include <cstring>
#include <stdexcept>

namespace blockchain::wallet {

namespace {

auto hmacSha512(ByteSpan key, ByteSpan data) -> ByteVec {
    ByteVec result(64);
    unsigned int len = 64;
    HMAC(EVP_sha512(), 
         reinterpret_cast<const unsigned char*>(key.data()), static_cast<int>(key.size()), 
         reinterpret_cast<const unsigned char*>(data.data()), data.size(), 
         reinterpret_cast<unsigned char*>(result.data()), &len);
    return result;
}

auto hash160(ByteSpan data) -> ByteVec {
    // SHA256 then RIPEMD160
    auto sha = core::crypto::sha256(data);
    ByteVec result(20);
    unsigned int len = 20;
    
    // Using OpenSSL 3 EVP for RIPEMD160
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    EVP_DigestInit_ex(ctx, EVP_ripemd160(), nullptr);
    EVP_DigestUpdate(ctx, sha.data(), sha.size());
    EVP_DigestFinal_ex(ctx, reinterpret_cast<unsigned char*>(result.data()), &len);
    EVP_MD_CTX_free(ctx);
    
    return result;
}

} // namespace

auto HDNode::getPrefixedPrivateKey() const -> ByteVec {
    ByteVec prefixed_priv;
    prefixed_priv.reserve(33);
    prefixed_priv.push_back(static_cast<Byte>(core::crypto::SignatureScheme::SECP256K1));
    prefixed_priv.insert(prefixed_priv.end(), private_key.begin(), private_key.end());
    return prefixed_priv;
}

auto HDNode::getPublicKey() const -> Result<ByteVec> {
    return core::crypto::derivePublicKey(getPrefixedPrivateKey());
}

auto BIP32::deriveMasterNode(ByteSpan seed) -> Result<HDNode> {
    if (seed.size() < 16 || seed.size() > 64) {
        return makeError(ErrorCode::kInvalidArgument, "Invalid seed length");
    }

    std::string key = "Bitcoin seed";
    auto I = hmacSha512(ByteSpan(reinterpret_cast<const Byte*>(key.data()), key.size()), seed);

    HDNode node;
    node.private_key = ByteVec(I.begin(), I.begin() + 32);
    node.chain_code = ByteVec(I.begin() + 32, I.end());
    node.depth = 0;
    node.child_num = 0;
    node.parent_fingerprint = 0;

    return node;
}

auto BIP32::deriveChildNode(const HDNode& parent, uint32_t index) -> Result<HDNode> {
    ByteVec data;
    bool is_hardened = (index >= kBIP32HardenedIndex);

    if (is_hardened) {
        data.push_back(Byte{0});
        data.insert(data.end(), parent.private_key.begin(), parent.private_key.end());
    } else {
        auto pubkey_res = parent.getPublicKey();
        if (!pubkey_res) return std::unexpected(pubkey_res.error());
        auto pubkey = pubkey_res.value();
        data.insert(data.end(), pubkey.begin(), pubkey.end());
    }

    data.push_back(static_cast<Byte>((index >> 24) & 0xFF));
    data.push_back(static_cast<Byte>((index >> 16) & 0xFF));
    data.push_back(static_cast<Byte>((index >> 8) & 0xFF));
    data.push_back(static_cast<Byte>((index >> 0) & 0xFF));

    auto I = hmacSha512(parent.chain_code, data);
    ByteSpan IL(I.data(), 32);
    ByteSpan IR(I.data() + 32, 32);

    // Compute child_private_key = (parse256(IL) + parent_private_key) (mod n)
    BIGNUM* bn_IL = BN_bin2bn(reinterpret_cast<const unsigned char*>(IL.data()), 32, nullptr);
    BIGNUM* bn_parent = BN_bin2bn(reinterpret_cast<const unsigned char*>(parent.private_key.data()), 32, nullptr);
    BIGNUM* bn_n = BN_new();
    BN_hex2bn(&bn_n, "FFFFFFFFFFFFFFFFFFFFFFFFFFFFFFFEBAAEDCE6AF48A03BBFD25E8CD0364141");

    // IL must be < n
    if (BN_cmp(bn_IL, bn_n) >= 0) {
        BN_free(bn_IL);
        BN_free(bn_parent);
        BN_free(bn_n);
        return makeError(ErrorCode::kSigningFailed, "Invalid derived key (IL >= n)");
    }

    BN_CTX* ctx = BN_CTX_new();
    BIGNUM* bn_child = BN_new();
    BN_mod_add(bn_child, bn_IL, bn_parent, bn_n, ctx);

    // if child is 0, invalid
    if (BN_is_zero(bn_child)) {
        BN_free(bn_IL);
        BN_free(bn_parent);
        BN_free(bn_n);
        BN_free(bn_child);
        BN_CTX_free(ctx);
        return makeError(ErrorCode::kSigningFailed, "Invalid derived key (child == 0)");
    }

    HDNode child;
    child.private_key = ByteVec(32, Byte{0});
    int bn_len = BN_num_bytes(bn_child);
    BN_bn2bin(bn_child, reinterpret_cast<unsigned char*>(child.private_key.data()) + (32 - bn_len));

    child.chain_code = ByteVec(IR.begin(), IR.end());
    child.depth = parent.depth + 1;
    child.child_num = index;

    auto parent_pubkey_res = parent.getPublicKey();
    if (!parent_pubkey_res) {
        // cleanup
        BN_free(bn_IL); BN_free(bn_parent); BN_free(bn_n); BN_free(bn_child); BN_CTX_free(ctx);
        return std::unexpected(parent_pubkey_res.error());
    }
    
    auto pubkey_hash = hash160(parent_pubkey_res.value());
    child.parent_fingerprint = (static_cast<uint32_t>(pubkey_hash[0]) << 24) |
                               (static_cast<uint32_t>(pubkey_hash[1]) << 16) |
                               (static_cast<uint32_t>(pubkey_hash[2]) << 8) |
                               (static_cast<uint32_t>(pubkey_hash[3]) << 0);

    BN_free(bn_IL);
    BN_free(bn_parent);
    BN_free(bn_n);
    BN_free(bn_child);
    BN_CTX_free(ctx);

    return child;
}

auto BIP32::derivePath(const HDNode& master, std::string_view path) -> Result<HDNode> {
    if (path.empty() || path[0] != 'm') {
        return makeError(ErrorCode::kInvalidArgument, "Path must start with 'm'");
    }

    HDNode current = master;
    std::size_t pos = 1;
    while (pos < path.size()) {
        if (path[pos] == '/') {
            pos++;
            continue;
        }

        std::size_t next_slash = path.find('/', pos);
        std::string_view token = path.substr(pos, next_slash - pos);
        
        bool hardened = false;
        if (!token.empty() && token.back() == '\'') {
            hardened = true;
            token.remove_suffix(1);
        }

        uint32_t index = std::stoul(std::string(token));
        if (hardened) {
            index |= kBIP32HardenedIndex;
        }

        auto next_node = deriveChildNode(current, index);
        if (!next_node) return next_node;
        current = next_node.value();

        pos = next_slash;
    }

    return current;
}

} // namespace blockchain::wallet
