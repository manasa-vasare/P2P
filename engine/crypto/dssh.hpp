// ============================================================================
// dssh.hpp - Domain-Separated Sponge Hash (DSSH / Custom Keccak-256)
//
// A 100% self-contained cryptographic sponge permutation engine written from
// first principles in C++17 (Zero third-party library dependencies / Zero OpenSSL).
//
// Key Mathematical Features:
//   - Sponge Construction (Absorbing and Squeezing phases over Keccak-f[1600])
//   - 24-round algebraic permutation:
//       1. θ (Theta) - Linear parity diffusion
//       2. ρ (Rho)   - Dispersion via triangular bitwise rotations
//       3. π (Pi)    - Coordinate permutation shuffling bit slices
//       4. χ (Chi)   - Non-linear algebraic confusion: A[x] ^ (~A[x+1] & A[x+2])
//       5. ι (Iota)  - Asymmetric round-constant injection
//   - Domain Separation: Injects distinct domain tags into the absorbing phase
//     to cryptographically isolate Data Shards, Parity Shards, Stripes, and Manifests.
// ============================================================================
#pragma once

#include <cstdint>
#include <string>
#include <vector>

enum class P2PDomain : uint8_t {
    GENERIC        = 0x06, // Standard cryptographic hashing
    SHARD_DATA     = 0x01, // Primary RS data shard (D0, D1)
    SHARD_PARITY   = 0x02, // Cauchy RS parity shard (P0)
    STRIPE_ROOT    = 0x03, // Stripe aggregate digest
    MANIFEST_ROOT  = 0x04  // Root file Content Identifier (CID)
};

class DSSH {
public:
    static constexpr size_t DIGEST_BYTES = 32;    // 256-bit cryptographic digest
    static constexpr size_t RATE_BYTES   = 136;   // 1088-bit absorbing rate
    static constexpr size_t STATE_WORDS  = 25;    // 1600-bit permutation state (5x5 uint64_t)

    // One-shot hashing helpers
    static std::string hash_bytes(const void* data, size_t len, P2PDomain domain = P2PDomain::GENERIC);
    static std::string hash_bytes(const std::vector<uint8_t>& data, P2PDomain domain = P2PDomain::GENERIC);
    static std::string hash_file(const std::string& filepath, P2PDomain domain = P2PDomain::MANIFEST_ROOT);

    static std::vector<uint8_t> hash_raw(const void* data, size_t len, P2PDomain domain = P2PDomain::GENERIC);

    // Formats raw byte digest as a lowercase 64-character hexadecimal string
    static std::string hex_of(const uint8_t* digest, size_t len = DIGEST_BYTES);

    // Permutation core function (24 rounds over 1600-bit state)
    static void keccak_f1600(uint64_t state[STATE_WORDS]);

    // Incremental streaming context for large files
    class Context {
    public:
        explicit Context(P2PDomain domain = P2PDomain::GENERIC);
        void update(const void* data, size_t len);
        void finalize(uint8_t out_digest[DIGEST_BYTES]);
        std::string finalize_hex();

    private:
        uint64_t state_[STATE_WORDS];
        uint8_t  buffer_[RATE_BYTES];
        size_t   buffer_len_ = 0;
        P2PDomain domain_;
    };
};
