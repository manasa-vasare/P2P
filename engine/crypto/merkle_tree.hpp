// ============================================================================
// merkle_tree.hpp - Hierarchical Merkle Tree Engine with O(log N) Proofs
//
// Replaces naive flat SHA-256 with a structured Hierarchical Merkle Tree:
//   - Slices file shards into leaf nodes
//   - Recursively folds adjacent hashes to compute the Merkle Root Hash
//   - Generates O(log N) Cryptographic Audit Proofs (Inclusion Proofs)
//   - Enables instant per-shard verification without rehashing the entire file
// Written from scratch in C++17 (Zero third-party Merkle libraries)
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <memory>

struct MerkleProofStep {
    std::string sibling_hash;
    bool is_left_sibling; // True if sibling was on the left, false if on the right
};

using MerkleProof = std::vector<MerkleProofStep>;

class MerkleTree {
public:
    MerkleTree();

    // Build the Merkle Tree from a list of raw binary shards/chunks
    void build_from_shards(const std::vector<std::vector<uint8_t>>& shards);

    // Build from precomputed leaf hashes
    void build_from_hashes(const std::vector<std::string>& leaf_hashes);

    // Get the top-level Merkle Root Hash (Content Identifier - CID)
    std::string root_hash() const;

    // Get the leaf hash for a specific shard index
    std::string leaf_hash(size_t index) const;

    // Total number of leaves (shards)
    size_t leaf_count() const { return leaf_hashes_.size(); }

    // Generate an O(log N) inclusion proof for shard at `index`
    MerkleProof generate_proof(size_t index) const;

    // Static verification: Verify that a shard belongs to the Merkle Root
    // using ONLY the shard data, its index, the O(log N) proof, and the root hash.
    // DOES NOT require having the rest of the file!
    static bool verify_proof(const std::vector<uint8_t>& shard_data,
                             size_t index,
                             const MerkleProof& proof,
                             const std::string& expected_root_hash);

    // Hash primitive helper
    static std::string hash_bytes(const void* data, size_t len);
    static std::string hash_pair(const std::string& left_hex, const std::string& right_hex);

private:
    std::vector<std::string> leaf_hashes_;
    std::vector<std::vector<std::string>> levels_; // levels_[0] = leaves, levels_.back()[0] = root
};
