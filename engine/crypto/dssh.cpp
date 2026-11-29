// ============================================================================
// dssh.cpp - Domain-Separated Sponge Hash (DSSH) Implementation
//
// 100% self-contained native C++17 cryptographic Sponge Permutation.
// Zero external libraries (Zero OpenSSL).
// ============================================================================
#include "dssh.hpp"

#include <cstring>
#include <fstream>
#include <iomanip>
#include <sstream>

// ----------------------------------------------------------------------------
// Mathematical Constants for Keccak-f[1600]
// ----------------------------------------------------------------------------

static inline uint64_t rotl64(uint64_t x, unsigned int n) {
    n &= 63;
    if (n == 0) return x;
    return (x << n) | (x >> (64 - n));
}

// 24 Round Constants (ι step)
static const uint64_t RC[24] = {
    0x0000000000000001ULL, 0x0000000000008082ULL, 0x800000000000808aULL, 0x8000000080008000ULL,
    0x000000000000808bULL, 0x0000000080000001ULL, 0x8000000080008081ULL, 0x8000000000008009ULL,
    0x000000000000008aULL, 0x0000000000000088ULL, 0x0000000080008009ULL, 0x000000008000000aULL,
    0x000000008000808bULL, 0x800000000000008bULL, 0x8000000000008089ULL, 0x8000000000008003ULL,
    0x8000000000008002ULL, 0x8000000000000080ULL, 0x000000000000800aULL, 0x800000008000000aULL,
    0x8000000080008081ULL, 0x8000000000008080ULL, 0x0000000080000001ULL, 0x8000000080008008ULL
};

// Triangular Bitwise Rotation Offsets (ρ step)
static const unsigned int RHO_OFFSETS[5][5] = {
    {  0, 36,  3, 41, 18 },
    {  1, 44, 10, 45,  2 },
    { 62,  6, 43, 15, 61 },
    { 28, 55, 25, 21, 56 },
    { 27, 20, 39,  8, 14 }
};

// ----------------------------------------------------------------------------
// Core 24-Round Keccak-f[1600] Permutation
// ----------------------------------------------------------------------------
void DSSH::keccak_f1600(uint64_t state[STATE_WORDS]) {
    for (int round = 0; round < 24; ++round) {
        // 1. θ (Theta) - Parity diffusion
        uint64_t C[5], D[5];
        for (int x = 0; x < 5; ++x) {
            C[x] = state[x] ^ state[x + 5] ^ state[x + 10] ^ state[x + 15] ^ state[x + 20];
        }
        for (int x = 0; x < 5; ++x) {
            D[x] = C[(x + 4) % 5] ^ rotl64(C[(x + 1) % 5], 1);
        }
        for (int x = 0; x < 5; ++x) {
            for (int y = 0; y < 5; ++y) {
                state[x + 5 * y] ^= D[x];
            }
        }

        // 2. ρ (Rho) & 3. π (Pi) - Bitwise dispersion and coordinate permutation
        uint64_t B[25];
        for (int x = 0; x < 5; ++x) {
            for (int y = 0; y < 5; ++y) {
                B[y + 5 * ((2 * x + 3 * y) % 5)] = rotl64(state[x + 5 * y], RHO_OFFSETS[x][y]);
            }
        }

        // 4. χ (Chi) - Non-linear algebraic confusion
        for (int x = 0; x < 5; ++x) {
            for (int y = 0; y < 5; ++y) {
                state[x + 5 * y] = B[x + 5 * y] ^ ((~B[((x + 1) % 5) + 5 * y]) & B[((x + 2) % 5) + 5 * y]);
            }
        }

        // 5. ι (Iota) - Symmetry breaking via round constant
        state[0] ^= RC[round];
    }
}

// ----------------------------------------------------------------------------
// Streaming Context Implementation
// ----------------------------------------------------------------------------
DSSH::Context::Context(P2PDomain domain) : domain_(domain) {
    std::memset(state_, 0, sizeof(state_));
    std::memset(buffer_, 0, sizeof(buffer_));
    buffer_len_ = 0;
}

void DSSH::Context::update(const void* data, size_t len) {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(data);
    while (len > 0) {
        size_t to_copy = std::min(len, RATE_BYTES - buffer_len_);
        std::memcpy(buffer_ + buffer_len_, p, to_copy);
        buffer_len_ += to_copy;
        p += to_copy;
        len -= to_copy;

        if (buffer_len_ == RATE_BYTES) {
            // Absorbing phase: XOR 136 bytes into the 17 state words (little-endian)
            for (size_t i = 0; i < RATE_BYTES / 8; ++i) {
                uint64_t word = 0;
                for (size_t b = 0; b < 8; ++b) {
                    word |= static_cast<uint64_t>(buffer_[i * 8 + b]) << (8 * b);
                }
                state_[i] ^= word;
            }
            keccak_f1600(state_);
            buffer_len_ = 0;
        }
    }
}

void DSSH::Context::finalize(uint8_t out_digest[DIGEST_BYTES]) {
    // Inject Domain Separation Tag and multirate padding (10*1)
    uint8_t domain_byte = static_cast<uint8_t>(domain_);
    buffer_[buffer_len_++] = domain_byte;

    // Pad with zeroes
    while (buffer_len_ < RATE_BYTES) {
        buffer_[buffer_len_++] = 0x00;
    }
    // Final bit of pad10*1
    buffer_[RATE_BYTES - 1] |= 0x80;

    // Absorb final padded block
    for (size_t i = 0; i < RATE_BYTES / 8; ++i) {
        uint64_t word = 0;
        for (size_t b = 0; b < 8; ++b) {
            word |= static_cast<uint64_t>(buffer_[i * 8 + b]) << (8 * b);
        }
        state_[i] ^= word;
    }
    keccak_f1600(state_);

    // Squeezing phase: extract 32 bytes (256 bits) from first 4 state words
    for (size_t i = 0; i < DIGEST_BYTES / 8; ++i) {
        uint64_t word = state_[i];
        for (size_t b = 0; b < 8; ++b) {
            out_digest[i * 8 + b] = static_cast<uint8_t>((word >> (8 * b)) & 0xFF);
        }
    }
}

std::string DSSH::Context::finalize_hex() {
    uint8_t digest[DIGEST_BYTES];
    finalize(digest);
    return hex_of(digest, DIGEST_BYTES);
}

// ----------------------------------------------------------------------------
// Static Helpers
// ----------------------------------------------------------------------------
std::string DSSH::hex_of(const uint8_t* digest, size_t len) {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (size_t i = 0; i < len; ++i) {
        oss << std::setw(2) << static_cast<int>(digest[i]);
    }
    return oss.str();
}

std::vector<uint8_t> DSSH::hash_raw(const void* data, size_t len, P2PDomain domain) {
    Context ctx(domain);
    ctx.update(data, len);
    std::vector<uint8_t> out(DIGEST_BYTES);
    ctx.finalize(out.data());
    return out;
}

std::string DSSH::hash_bytes(const void* data, size_t len, P2PDomain domain) {
    Context ctx(domain);
    ctx.update(data, len);
    return ctx.finalize_hex();
}

std::string DSSH::hash_bytes(const std::vector<uint8_t>& data, P2PDomain domain) {
    return hash_bytes(data.data(), data.size(), domain);
}

std::string DSSH::hash_file(const std::string& filepath, P2PDomain domain) {
    std::ifstream in(filepath, std::ios::binary);
    if (!in) {
        throw std::runtime_error("DSSH cannot open file: " + filepath);
    }
    Context ctx(domain);
    std::vector<char> buf(64 * 1024);
    while (in) {
        in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
        std::streamsize got = in.gcount();
        if (got > 0) {
            ctx.update(buf.data(), static_cast<size_t>(got));
        }
    }
    return ctx.finalize_hex();
}
