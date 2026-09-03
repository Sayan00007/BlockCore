// ==============================================================================
// BlockCore — Merkle Tree Implementation
// ==============================================================================

#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <algorithm>
#include <cstring>
#include <vector>

namespace blockchain::core {

// ==============================================================================
// Internal Helpers
// ==============================================================================

namespace {

/// Concatenate two hashes and compute doubleSha256 of the result
auto hashPair(const Hash256& left, const Hash256& right) -> Hash256 {
    // Concatenate: left (32 bytes) || right (32 bytes) = 64 bytes
    std::array<Byte, kHashSize * 2> combined{};
    std::memcpy(combined.data(), left.data(), kHashSize);
    std::memcpy(combined.data() + kHashSize, right.data(), kHashSize);
    return crypto::doubleSha256(ByteSpan{combined.data(), combined.size()});
}

}  // namespace

// ==============================================================================
// Merkle Root Computation
// ==============================================================================

auto computeMerkleRoot(std::span<const Hash256> tx_hashes) -> Hash256 {
    if (tx_hashes.empty()) {
        return kNullHash;
    }

    if (tx_hashes.size() == 1) {
        return tx_hashes[0];
    }

    // Build the tree iteratively, bottom-up
    std::vector<Hash256> current_level(tx_hashes.begin(), tx_hashes.end());

    while (current_level.size() > 1) {
        std::vector<Hash256> next_level;
        next_level.reserve((current_level.size() + 1) / 2);

        for (std::size_t i = 0; i < current_level.size(); i += 2) {
            if (i + 1 < current_level.size()) {
                // Pair exists: hash(left || right)
                next_level.push_back(hashPair(current_level[i], current_level[i + 1]));
            } else {
                // Odd node out: duplicate it (Bitcoin convention)
                next_level.push_back(hashPair(current_level[i], current_level[i]));
            }
        }

        current_level = std::move(next_level);
    }

    return current_level[0];
}

auto computeMerkleRoot(std::span<const Transaction> transactions) -> Hash256 {
    if (transactions.empty()) {
        return kNullHash;
    }

    // Hash each transaction to produce leaf hashes
    std::vector<Hash256> tx_hashes;
    tx_hashes.reserve(transactions.size());
    for (const auto& tx : transactions) {
        tx_hashes.push_back(tx.hash());
    }

    return computeMerkleRoot(std::span<const Hash256>{tx_hashes});
}

// ==============================================================================
// Merkle Proof Generation
// ==============================================================================

auto generateMerkleProof(std::span<const Hash256> tx_hashes,
                         std::size_t tx_index) -> MerkleProof {
    MerkleProof proof;

    if (tx_hashes.empty() || tx_index >= tx_hashes.size()) {
        // Invalid index — return empty proof
        return proof;
    }

    proof.tx_hash = tx_hashes[tx_index];
    proof.merkle_root = computeMerkleRoot(tx_hashes);

    if (tx_hashes.size() == 1) {
        // Single tx: root == tx_hash, no proof hashes needed
        return proof;
    }

    // Build the tree level by level, collecting sibling hashes
    std::vector<Hash256> current_level(tx_hashes.begin(), tx_hashes.end());
    std::size_t current_index = tx_index;

    while (current_level.size() > 1) {
        // If odd number of nodes, duplicate the last
        if (current_level.size() % 2 != 0) {
            current_level.push_back(current_level.back());
        }

        // Find sibling
        std::size_t sibling_index;
        bool sibling_is_right;
        if (current_index % 2 == 0) {
            // Current is left child; sibling is right
            sibling_index = current_index + 1;
            sibling_is_right = true;
        } else {
            // Current is right child; sibling is left
            sibling_index = current_index - 1;
            sibling_is_right = false;
        }

        proof.proof_hashes.push_back(current_level[sibling_index]);
        proof.proof_directions.push_back(sibling_is_right);

        // Build next level
        std::vector<Hash256> next_level;
        next_level.reserve(current_level.size() / 2);
        for (std::size_t i = 0; i < current_level.size(); i += 2) {
            next_level.push_back(hashPair(current_level[i], current_level[i + 1]));
        }

        current_index /= 2;
        current_level = std::move(next_level);
    }

    return proof;
}

// ==============================================================================
// Merkle Proof Verification
// ==============================================================================

auto verifyMerkleProof(const MerkleProof& proof) -> bool {
    if (proof.proof_hashes.size() != proof.proof_directions.size()) {
        return false;
    }

    Hash256 current = proof.tx_hash;

    for (std::size_t i = 0; i < proof.proof_hashes.size(); ++i) {
        if (proof.proof_directions[i]) {
            // Sibling is on the right: hash(current || sibling)
            current = hashPair(current, proof.proof_hashes[i]);
        } else {
            // Sibling is on the left: hash(sibling || current)
            current = hashPair(proof.proof_hashes[i], current);
        }
    }

    return current == proof.merkle_root;
}

}  // namespace blockchain::core
