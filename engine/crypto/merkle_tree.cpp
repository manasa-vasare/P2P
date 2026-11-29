// ============================================================================
// merkle_tree.cpp - Hierarchical Merkle Tree Engine implementation
// ============================================================================
#include "merkle_tree.hpp"

#include <openssl/evp.h>
#include <iomanip>
#include <sstream>
#include <stdexcept>

MerkleTree::MerkleTree() {}

std::string MerkleTree::hash_bytes(const void* data, size_t len) {
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("EVP_MD_CTX_new failed");
    unsigned char digest[EVP_MAX_MD_SIZE];
    unsigned int dlen = 0;

    EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr);
    EVP_DigestUpdate(ctx, data, len);
    EVP_DigestFinal_ex(ctx, digest, &dlen);
    EVP_MD_CTX_free(ctx);

    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (unsigned int i = 0; i < dlen; ++i) {
        oss << std::setw(2) << static_cast<int>(digest[i]);
    }
    return oss.str();
}

std::string MerkleTree::hash_pair(const std::string& left_hex, const std::string& right_hex) {
    std::string combined = left_hex + right_hex;
    return hash_bytes(combined.data(), combined.size());
}

void MerkleTree::build_from_shards(const std::vector<std::vector<uint8_t>>& shards) {
    std::vector<std::string> hashes;
    hashes.reserve(shards.size());
    for (const auto& shard : shards) {
        hashes.push_back(hash_bytes(shard.data(), shard.size()));
    }
    build_from_hashes(hashes);
}

void MerkleTree::build_from_hashes(const std::vector<std::string>& leaf_hashes) {
    leaf_hashes_ = leaf_hashes;
    levels_.clear();

    if (leaf_hashes_.empty()) {
        levels_.push_back({hash_bytes("", 0)});
        return;
    }

    levels_.push_back(leaf_hashes_);
    std::vector<std::string> current = leaf_hashes_;

    while (current.size() > 1) {
        std::vector<std::string> next_level;
        for (size_t i = 0; i < current.size(); i += 2) {
            if (i + 1 < current.size()) {
                next_level.push_back(hash_pair(current[i], current[i + 1]));
            } else {
                // Odd leaf: pair with itself
                next_level.push_back(hash_pair(current[i], current[i]));
            }
        }
        levels_.push_back(next_level);
        current = next_level;
    }
}

std::string MerkleTree::root_hash() const {
    if (levels_.empty() || levels_.back().empty()) return "";
    return levels_.back()[0];
}

std::string MerkleTree::leaf_hash(size_t index) const {
    if (index < leaf_hashes_.size()) return leaf_hashes_[index];
    return "";
}

MerkleProof MerkleTree::generate_proof(size_t index) const {
    MerkleProof proof;
    if (index >= leaf_hashes_.size()) return proof;

    size_t curr_idx = index;
    for (size_t l = 0; l + 1 < levels_.size(); ++l) {
        const auto& level = levels_[l];
        bool is_right_child = (curr_idx % 2 == 1);
        size_t sibling_idx = is_right_child ? (curr_idx - 1) : (curr_idx + 1);

        MerkleProofStep step;
        if (sibling_idx < level.size()) {
            step.sibling_hash = level[sibling_idx];
        } else {
            // Sibling was paired with itself
            step.sibling_hash = level[curr_idx];
        }
        step.is_left_sibling = is_right_child; // If current is right, sibling is left
        proof.push_back(step);

        curr_idx /= 2;
    }
    return proof;
}

bool MerkleTree::verify_proof(const std::vector<uint8_t>& shard_data,
                             size_t /*index*/,
                             const MerkleProof& proof,
                             const std::string& expected_root_hash) {
    std::string current_hash = hash_bytes(shard_data.data(), shard_data.size());

    for (const auto& step : proof) {
        if (step.is_left_sibling) {
            current_hash = hash_pair(step.sibling_hash, current_hash);
        } else {
            current_hash = hash_pair(current_hash, step.sibling_hash);
        }
    }

    return (current_hash == expected_root_hash);
}
