// ============================================================================
// dht_id.cpp - 256-bit Identifier implementation (Kademlia XOR Metric)
// ============================================================================
#include "dht_id.hpp"

#include <openssl/evp.h>
#include <openssl/rand.h>

#include <algorithm>
#include <cstdio>
#include <iomanip>
#include <sstream>
#include <stdexcept>

DHTId::DHTId() {
    bytes_.fill(0);
}

DHTId::DHTId(const std::array<uint8_t, NUM_BYTES>& bytes) : bytes_(bytes) {}

DHTId::DHTId(const std::string& hex_str) {
    bytes_.fill(0);
    std::string clean;
    for (char c : hex_str) {
        if ((c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F')) {
            clean.push_back(c);
        }
    }
    size_t count = std::min(clean.size() / 2, NUM_BYTES);
    for (size_t i = 0; i < count; ++i) {
        std::string byte_str = clean.substr(i * 2, 2);
        bytes_[i] = static_cast<uint8_t>(std::stoul(byte_str, nullptr, 16));
    }
}

DHTId DHTId::from_data(const void* data, size_t len) {
    std::array<uint8_t, NUM_BYTES> digest;
    EVP_MD_CTX* ctx = EVP_MD_CTX_new();
    if (!ctx) throw std::runtime_error("EVP_MD_CTX_new failed");
    if (EVP_DigestInit_ex(ctx, EVP_sha256(), nullptr) != 1 ||
        EVP_DigestUpdate(ctx, data, len) != 1) {
        EVP_MD_CTX_free(ctx);
        throw std::runtime_error("EVP_DigestUpdate failed");
    }
    unsigned int dlen = 0;
    if (EVP_DigestFinal_ex(ctx, digest.data(), &dlen) != 1) {
        EVP_MD_CTX_free(ctx);
        throw std::runtime_error("EVP_DigestFinal_ex failed");
    }
    EVP_MD_CTX_free(ctx);
    return DHTId(digest);
}

DHTId DHTId::from_sha256_hex(const std::string& hex_sha256) {
    return DHTId(hex_sha256);
}

DHTId DHTId::random_id() {
    std::array<uint8_t, NUM_BYTES> bytes;
    if (RAND_bytes(bytes.data(), static_cast<int>(bytes.size())) != 1) {
        // Fallback pseudorandom
        for (size_t i = 0; i < bytes.size(); ++i) {
            bytes[i] = static_cast<uint8_t>(rand() & 0xFF);
        }
    }
    return DHTId(bytes);
}

std::string DHTId::to_hex() const {
    std::ostringstream oss;
    oss << std::hex << std::setfill('0');
    for (uint8_t b : bytes_) {
        oss << std::setw(2) << static_cast<int>(b);
    }
    return oss.str();
}

DHTId DHTId::xor_distance(const DHTId& other) const {
    std::array<uint8_t, NUM_BYTES> dist;
    for (size_t i = 0; i < NUM_BYTES; ++i) {
        dist[i] = bytes_[i] ^ other.bytes_[i];
    }
    return DHTId(dist);
}

bool DHTId::bit_at(size_t index) const {
    if (index >= NUM_BYTES * 8) return false;
    size_t byte_idx = index / 8;
    size_t bit_offset = 7 - (index % 8); // MSB first
    return (bytes_[byte_idx] >> bit_offset) & 1;
}

size_t DHTId::common_prefix_length(const DHTId& other) const {
    size_t len = 0;
    for (size_t i = 0; i < NUM_BYTES; ++i) {
        uint8_t diff = bytes_[i] ^ other.bytes_[i];
        if (diff == 0) {
            len += 8;
        } else {
            // Count leading zeros in diff
            for (int b = 7; b >= 0; --b) {
                if (((diff >> b) & 1) == 0) {
                    len++;
                } else {
                    break;
                }
            }
            break;
        }
    }
    return len;
}

bool DHTId::operator<(const DHTId& other) const {
    return bytes_ < other.bytes_;
}
