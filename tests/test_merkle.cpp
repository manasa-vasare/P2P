// ============================================================================
// test_merkle.cpp - Verification for Hierarchical Merkle Tree Engine
// ============================================================================
#include "engine/crypto/merkle_tree.hpp"
#include <iostream>
#include <vector>
#include <string>
#include <cassert>

int main() {
    std::cout << "=================================================================\n";
    std::cout << "  TESTING HIERARCHICAL MERKLE TREE & O(log N) INCLUSION PROOFS   \n";
    std::cout << "=================================================================\n";

    // 1. Create 8 distinct shards (leaves)
    std::vector<std::vector<uint8_t>> shards;
    for (int i = 0; i < 8; ++i) {
        std::string s = "P2P Shard Data Payload Block #" + std::to_string(i) + " -- Resilient Storage";
        shards.push_back(std::vector<uint8_t>(s.begin(), s.end()));
    }
    std::cout << "[1] Generated " << shards.size() << " distinct file shards.\n";

    // 2. Build Merkle Tree
    MerkleTree tree;
    tree.build_from_shards(shards);
    std::string root = tree.root_hash();
    std::cout << "[2] Computed Merkle Root Hash (CID):\n    " << root << "\n";

    // 3. Generate O(log N) Inclusion Proof for Shard #3
    size_t target_idx = 3;
    MerkleProof proof = tree.generate_proof(target_idx);
    std::cout << "[3] Generated Audit Proof for Shard #" << target_idx << ":\n";
    std::cout << "    Proof Depth: " << proof.size() << " audit hashes (O(log 8) = 3)\n";
    for (size_t s = 0; s < proof.size(); ++s) {
        std::cout << "    Level " << s << " sibling: " << proof[s].sibling_hash.substr(0, 16)
                  << "... [Side: " << (proof[s].is_left_sibling ? "LEFT" : "RIGHT") << "]\n";
    }

    // 4. Verify valid proof
    bool valid = MerkleTree::verify_proof(shards[target_idx], target_idx, proof, root);
    std::cout << "[4] Authenticating Shard #" << target_idx << " against Root Hash...\n";
    if (valid) {
        std::cout << "    [SUCCESS] Shard #" << target_idx << " authenticated with O(log N) proof!\n";
    } else {
        std::cerr << "    [FAIL] Shard verification failed!\n";
        return 1;
    }

    // 5. Tamper detection: Flip 1 byte in the shard
    std::cout << "[5] Tamper Resistance Check: Corrupting 1 byte in Shard #" << target_idx << "...\n";
    auto corrupted = shards[target_idx];
    corrupted[0] ^= 0xFF; // Bit flip attack
    bool tamper_detected = !MerkleTree::verify_proof(corrupted, target_idx, proof, root);
    if (tamper_detected) {
        std::cout << "    [SUCCESS] Corrupted shard REJECTED instantly by Merkle proof!\n";
    } else {
        std::cerr << "    [FAIL] Tampered shard was falsely accepted!\n";
        return 1;
    }

    std::cout << "\n=================================================================\n";
    std::cout << "  TEST PASSED: 100% MERKLE CRYPTOGRAPHIC VERIFICATION PROVEN!    \n";
    std::cout << "  Supports per-chunk verification without rehashing whole file!  \n";
    std::cout << "=================================================================\n";
    return 0;
}
