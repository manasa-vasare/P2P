// ============================================================================
// routing_table.hpp - Kademlia Routing Table with k-buckets (Pure P2P)
// ============================================================================
#pragma once

#include <cstdint>
#include <deque>
#include <mutex>
#include <vector>

#include "dht_id.hpp"
#include "node_contact.hpp"

class RoutingTable {
public:
    static constexpr size_t K_BUCKET_SIZE = 8;
    static constexpr size_t NUM_BUCKETS = 256;

    explicit RoutingTable(const DHTId& self_id);

    const DHTId& self_id() const { return self_id_; }

    // Insert or refresh contact
    bool add_or_update(const NodeContact& contact);

    // Remove or mark contact failed
    void mark_failed(const DHTId& id);

    // Query closest nodes to target ID sorted by XOR distance
    std::vector<NodeContact> find_closest_nodes(const DHTId& target, size_t count = K_BUCKET_SIZE) const;

    // Retrieve all active contacts
    std::vector<NodeContact> all_contacts() const;

    // Total count of contacts
    size_t size() const;

private:
    DHTId self_id_;
    mutable std::mutex mu_;
    std::vector<std::deque<NodeContact>> buckets_;

    size_t get_bucket_index(const DHTId& id) const;
};
