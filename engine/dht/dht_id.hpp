// ============================================================================
// dht_id.hpp - 256-bit Identifier for Pure P2P DHT (Kademlia XOR Metric)
// ============================================================================
#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <vector>

class DHTId {
public:
    static constexpr size_t NUM_BYTES = 32; // 256-bit key space

    DHTId();
    explicit DHTId(const std::array<uint8_t, NUM_BYTES>& bytes);
    explicit DHTId(const std::string& hex_str);

    // Compute SHA-256 hash of arbitrary bytes to form a DHTId
    static DHTId from_data(const void* data, size_t len);
    static DHTId from_sha256_hex(const std::string& hex_sha256);
    static DHTId random_id();

    const std::array<uint8_t, NUM_BYTES>& bytes() const { return bytes_; }
    std::string to_hex() const;

    // XOR distance metric
    DHTId xor_distance(const DHTId& other) const;

    // Bit operations
    bool bit_at(size_t index) const; // 0 to 255 (MSB to LSB)
    size_t common_prefix_length(const DHTId& other) const;

    // Relational operators for ordering
    bool operator==(const DHTId& other) const { return bytes_ == other.bytes_; }
    bool operator!=(const DHTId& other) const { return bytes_ != other.bytes_; }
    bool operator<(const DHTId& other) const;
    bool operator>(const DHTId& other) const { return other < *this; }

private:
    std::array<uint8_t, NUM_BYTES> bytes_;
};
