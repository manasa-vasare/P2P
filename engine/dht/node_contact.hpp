// ============================================================================
// node_contact.hpp - Node Contact Info in the P2P DHT
// ============================================================================
#pragma once

#include <chrono>
#include <cstdint>
#include <string>

#include "dht_id.hpp"

struct NodeContact {
    DHTId id;
    std::string ip;
    uint16_t port = 0;
    uint64_t last_seen_ms = 0;
    bool is_alive = true;

    NodeContact() = default;
    NodeContact(const DHTId& node_id, const std::string& node_ip, uint16_t node_port)
        : id(node_id), ip(node_ip), port(node_port) {
        touch();
    }

    void touch() {
        last_seen_ms = static_cast<uint64_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(
                std::chrono::system_clock::now().time_since_epoch()).count());
        is_alive = true;
    }
};
