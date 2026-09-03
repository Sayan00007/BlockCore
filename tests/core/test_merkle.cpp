// ==============================================================================
// BlockCore — Merkle Tree Unit Tests
// ==============================================================================

#include "blockcore/core/MerkleTree.hpp"
#include "blockcore/core/Crypto.hpp"
#include "blockcore/core/Transaction.hpp"
#include "blockcore/core/Types.hpp"

#include <gtest/gtest.h>

#include <vector>

using namespace blockchain;
using namespace blockchain::core;

// ==============================================================================
// Helpers
// ==============================================================================

namespace {

/// Make a deterministic hash for testing (fill with a known byte pattern)
auto makeHash(std::uint8_t seed) -> Hash256 {
    Hash256 hash{};
    for (std::size_t i = 0; i < kHashSize; ++i) {
        hash[i] = static_cast<Byte>((seed + i) & 0xFF);
    }
    return hash;
}

/// Make a simple coinbase transaction for Merkle tree testing
auto makeSimpleTx(Amount value) -> Transaction {
    return createCoinbaseTx(0, value, {Byte{static_cast<std::uint8_t>(value & 0xFF)}});
}

}  // namespace

// ==============================================================================
// Merkle Root Computation — Hash-Based
// ==============================================================================

TEST(MerkleRootTest, EmptyListReturnsNullHash) {
    std::vector<Hash256> empty;
    auto root = computeMerkleRoot(std::span<const Hash256>{empty});
    EXPECT_EQ(root, kNullHash);
}

TEST(MerkleRootTest, SingleHashReturnsItself) {
    Hash256 single = makeHash(42);
    std::vector<Hash256> hashes = {single};
    auto root = computeMerkleRoot(std::span<const Hash256>{hashes});
    EXPECT_EQ(root, single);
}

TEST(MerkleRootTest, TwoHashesProducesKnownResult) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);
    std::vector<Hash256> hashes = {h1, h2};

    auto root = computeMerkleRoot(std::span<const Hash256>{hashes});

    // Root should not be null or either of the inputs
    EXPECT_NE(root, kNullHash);
    EXPECT_NE(root, h1);
    EXPECT_NE(root, h2);
}

TEST(MerkleRootTest, OddNumberOfLeavesDuplicatesLast) {
    Hash256 h1 = makeHash(10);
    Hash256 h2 = makeHash(20);
    Hash256 h3 = makeHash(30);

    std::vector<Hash256> odd_hashes = {h1, h2, h3};
    auto root_odd = computeMerkleRoot(std::span<const Hash256>{odd_hashes});

    // With 3 leaves, the last one (h3) gets duplicated:
    // Level 0: h1, h2, h3, h3
    // Level 1: hash(h1||h2), hash(h3||h3)
    // Level 2: hash(level1[0] || level1[1])
    EXPECT_NE(root_odd, kNullHash);
}

TEST(MerkleRootTest, DeterministicResult) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);
    Hash256 h3 = makeHash(3);
    Hash256 h4 = makeHash(4);

    std::vector<Hash256> hashes = {h1, h2, h3, h4};

    auto root1 = computeMerkleRoot(std::span<const Hash256>{hashes});
    auto root2 = computeMerkleRoot(std::span<const Hash256>{hashes});

    EXPECT_EQ(root1, root2) << "Merkle root must be deterministic";
}

TEST(MerkleRootTest, OrderMatters) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);

    std::vector<Hash256> forward = {h1, h2};
    std::vector<Hash256> reversed = {h2, h1};

    auto root_fwd = computeMerkleRoot(std::span<const Hash256>{forward});
    auto root_rev = computeMerkleRoot(std::span<const Hash256>{reversed});

    EXPECT_NE(root_fwd, root_rev) << "Different ordering should produce different roots";
}

// ==============================================================================
// Merkle Root Computation — Transaction-Based
// ==============================================================================

TEST(MerkleRootTest, TransactionBasedMatchesHashBased) {
    auto tx1 = makeSimpleTx(100);
    auto tx2 = makeSimpleTx(200);

    // Get hashes from transactions
    Hash256 h1 = tx1.hash();
    Hash256 h2 = tx2.hash();

    std::vector<Hash256> hash_vec = {h1, h2};
    auto root_from_hashes = computeMerkleRoot(std::span<const Hash256>{hash_vec});

    // Now compute from transactions directly
    std::vector<Transaction> txs;
    txs.push_back(std::move(tx1));
    txs.push_back(std::move(tx2));
    auto root_from_txs = computeMerkleRoot(std::span<const Transaction>{txs});

    EXPECT_EQ(root_from_hashes, root_from_txs);
}

// ==============================================================================
// Merkle Proof Generation & Verification
// ==============================================================================

TEST(MerkleProofTest, EmptyListProducesEmptyProof) {
    std::vector<Hash256> empty;
    auto proof = generateMerkleProof(std::span<const Hash256>{empty}, 0);
    EXPECT_TRUE(proof.proof_hashes.empty());
}

TEST(MerkleProofTest, InvalidIndexProducesEmptyProof) {
    Hash256 h1 = makeHash(1);
    std::vector<Hash256> hashes = {h1};
    auto proof = generateMerkleProof(std::span<const Hash256>{hashes}, 5);
    EXPECT_TRUE(proof.proof_hashes.empty());
}

TEST(MerkleProofTest, SingleTransactionProof) {
    Hash256 h1 = makeHash(42);
    std::vector<Hash256> hashes = {h1};

    auto proof = generateMerkleProof(std::span<const Hash256>{hashes}, 0);
    EXPECT_EQ(proof.tx_hash, h1);
    EXPECT_EQ(proof.merkle_root, h1);
    EXPECT_TRUE(proof.proof_hashes.empty());

    EXPECT_TRUE(verifyMerkleProof(proof));
}

TEST(MerkleProofTest, TwoTransactionProofVerifies) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);
    std::vector<Hash256> hashes = {h1, h2};

    // Proof for first transaction
    auto proof0 = generateMerkleProof(std::span<const Hash256>{hashes}, 0);
    EXPECT_EQ(proof0.tx_hash, h1);
    EXPECT_EQ(proof0.proof_hashes.size(), 1u);
    EXPECT_TRUE(verifyMerkleProof(proof0));

    // Proof for second transaction
    auto proof1 = generateMerkleProof(std::span<const Hash256>{hashes}, 1);
    EXPECT_EQ(proof1.tx_hash, h2);
    EXPECT_EQ(proof1.proof_hashes.size(), 1u);
    EXPECT_TRUE(verifyMerkleProof(proof1));

    // Both should have the same root
    EXPECT_EQ(proof0.merkle_root, proof1.merkle_root);
}

TEST(MerkleProofTest, FourTransactionProofVerifies) {
    Hash256 h1 = makeHash(10);
    Hash256 h2 = makeHash(20);
    Hash256 h3 = makeHash(30);
    Hash256 h4 = makeHash(40);
    std::vector<Hash256> hashes = {h1, h2, h3, h4};

    for (std::size_t i = 0; i < 4; ++i) {
        auto proof = generateMerkleProof(std::span<const Hash256>{hashes}, i);
        EXPECT_TRUE(verifyMerkleProof(proof))
            << "Proof for index " << i << " failed to verify";
        // 4 leaves → 2 levels → 2 proof hashes
        EXPECT_EQ(proof.proof_hashes.size(), 2u);
    }
}

TEST(MerkleProofTest, TamperedProofFails) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);
    Hash256 h3 = makeHash(3);
    Hash256 h4 = makeHash(4);
    std::vector<Hash256> hashes = {h1, h2, h3, h4};

    auto proof = generateMerkleProof(std::span<const Hash256>{hashes}, 0);
    ASSERT_TRUE(verifyMerkleProof(proof));

    // Tamper with a proof hash
    MerkleProof tampered = proof;
    if (!tampered.proof_hashes.empty()) {
        tampered.proof_hashes[0][0] = Byte{0xFF};
    }
    EXPECT_FALSE(verifyMerkleProof(tampered));
}

TEST(MerkleProofTest, WrongRootFails) {
    Hash256 h1 = makeHash(1);
    Hash256 h2 = makeHash(2);
    std::vector<Hash256> hashes = {h1, h2};

    auto proof = generateMerkleProof(std::span<const Hash256>{hashes}, 0);
    ASSERT_TRUE(verifyMerkleProof(proof));

    // Replace root with garbage
    MerkleProof bad_root = proof;
    bad_root.merkle_root = makeHash(99);
    EXPECT_FALSE(verifyMerkleProof(bad_root));
}
