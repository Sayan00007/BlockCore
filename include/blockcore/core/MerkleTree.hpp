#pragma once

// ==============================================================================
// BlockCore — Merkle Tree
// ==============================================================================
//
// Binary hash tree built from transaction hashes.
// Used for:
//   1. Computing the Merkle root stored in the block header
//   2. Generating Merkle proofs for SPV (Simplified Payment Verification)
//   3. Efficiently verifying transaction inclusion
//
// Algorithm:
//   - Leaf nodes are double-SHA256 of each transaction's serialized form
//   - Internal nodes are double-SHA256(left_child || right_child)
//   - If a level has an odd number of nodes, the last node is duplicated
//
// ==============================================================================

#include "blockcore/core/Types.hpp"

#include <span>
#include <vector>

namespace blockchain::core {

// Forward declaration
class Transaction;

// ==============================================================================
// Merkle Proof (for SPV clients)
// ==============================================================================

struct MerkleProof {
    Hash256              tx_hash;          ///< The transaction hash being proved
    std::vector<Hash256> proof_hashes;     ///< Sibling hashes along the path to root
    std::vector<bool>    proof_directions; ///< true = sibling is on the right
    Hash256              merkle_root;      ///< The expected root
};

// ==============================================================================
// Merkle Tree Functions
// ==============================================================================

/// Compute the Merkle root from a list of transaction hashes
/// @param tx_hashes  The leaf-level hashes (one per transaction)
/// @return The Merkle root hash
[[nodiscard]] auto computeMerkleRoot(std::span<const Hash256> tx_hashes) -> Hash256;

/// Compute the Merkle root directly from a list of transactions
/// (Convenience wrapper: hashes each transaction, then computes root)
[[nodiscard]] auto computeMerkleRoot(std::span<const Transaction> transactions) -> Hash256;

/// Generate a Merkle proof for the transaction at the given index
/// @param tx_hashes  All transaction hashes in the block
/// @param tx_index   Index of the transaction to prove
/// @return The Merkle proof, or empty if index is out of bounds
[[nodiscard]] auto generateMerkleProof(std::span<const Hash256> tx_hashes,
                                       std::size_t tx_index) -> MerkleProof;

/// Verify a Merkle proof against an expected root
/// @param proof  The Merkle proof to verify
/// @return true if the proof is valid (tx_hash is in the tree with the given root)
[[nodiscard]] auto verifyMerkleProof(const MerkleProof& proof) -> bool;

}  // namespace blockchain::core
