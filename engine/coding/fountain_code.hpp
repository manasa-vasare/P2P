// ============================================================================
// fountain_code.hpp - Modern Rateless Fountain / Luby Transform (LT) Codec
//
// Replaces 1960s Reed-Solomon with modern (2002-2011) Rateless Erasure Coding:
//   - Slices file into K source symbols
//   - Generates endless encoded "droplets" via Soliton pseudo-random degree XOR
//   - Decodes using an O(K log K) Belief-Propagation Peeling Decoder (Pure bitwise XOR)
//   - Zero Galois Field matrix inversion; zero CPU bottleneck
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>
#include <set>

struct Droplet {
    uint32_t droplet_id = 0;       // Unique droplet sequence / seed
    uint32_t degree = 0;           // Number of source symbols XORed
    std::vector<uint32_t> indices; // Indices of source symbols included
    std::vector<uint8_t> data;     // XORed payload (size = symbol_size)
};

class FountainCodec {
public:
    explicit FountainCodec(size_t symbol_size = 65536);

    size_t symbol_size() const { return symbol_size_; }

    // Split file into K source symbols (zero-padded)
    std::vector<std::vector<uint8_t>> split_into_symbols(const std::vector<uint8_t>& file_data,
                                                         uint64_t& out_original_size) const;

    // Generate N encoded droplets from K source symbols
    // If N == K, generates standard systematic/fountain set.
    // If N > K, generates redundant rateless droplets (e.g. N = 1.5 * K).
    std::vector<Droplet> encode(const std::vector<std::vector<uint8_t>>& source_symbols,
                                size_t num_droplets_to_generate) const;

    // Peeling Decoder (Belief Propagation over Bipartite Graph):
    // Reconstructs all K source symbols from any subset of received droplets.
    // Returns true if 100% of the K source symbols were successfully peeled.
    bool decode(const std::vector<Droplet>& received_droplets,
                size_t K,
                std::vector<std::vector<uint8_t>>& out_source_symbols,
                std::vector<std::string>& out_peel_log) const;

    // Reassemble original file from decoded source symbols
    std::vector<uint8_t> reassemble(const std::vector<std::vector<uint8_t>>& source_symbols,
                                    uint64_t original_size) const;

private:
    size_t symbol_size_;

    // Robust Soliton-inspired degree sampling
    uint32_t sample_degree(uint32_t seed, size_t K) const;
    std::vector<uint32_t> select_neighbors(uint32_t seed, uint32_t degree, size_t K) const;
};
