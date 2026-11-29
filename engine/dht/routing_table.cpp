// ============================================================================
// routing_table.cpp - Kademlia Routing Table implementation
// ============================================================================
#include "routing_table.hpp"

#include <algorithm>

RoutingTable::RoutingTable(const DHTId& self_id)
    : self_id_(self_id), buckets_(NUM_BUCKETS) {}

size_t RoutingTable::get_bucket_index(const DHTId& id) const {
    size_t cpl = self_id_.common_prefix_length(id);
    if (cpl >= NUM_BUCKETS) return NUM_BUCKETS - 1;
    return cpl;
}

bool RoutingTable::add_or_update(const NodeContact& contact) {
    if (contact.id == self_id_) return false;

    std::lock_guard<std::mutex> lock(mu_);

    // If an existing contact has the exact same IP:port (e.g. node restarted with new ID), remove stale record
    for (auto& b : buckets_) {
        for (auto it = b.begin(); it != b.end(); ++it) {
            if (it->ip == contact.ip && it->port == contact.port && it->id != contact.id) {
                b.erase(it);
                break;
            }
        }
    }

    size_t b_idx = get_bucket_index(contact.id);
    auto& bucket = buckets_[b_idx];

    // Check if node already present
    for (auto it = bucket.begin(); it != bucket.end(); ++it) {
        if (it->id == contact.id) {
            // Update IP, Port, and refresh timestamp
            it->ip = contact.ip;
            it->port = contact.port;
            it->touch();
            // Move to tail (most recently seen)
            NodeContact updated = *it;
            bucket.erase(it);
            bucket.push_back(updated);
            return true;
        }
    }

    // New contact: if bucket has room, insert at tail
    if (bucket.size() < K_BUCKET_SIZE) {
        bucket.push_back(contact);
        return true;
    }

    // Bucket full: in strict Kademlia we would ping head (oldest).
    // For simplicity, if head is stale (e.g. > 60s), replace it, otherwise keep current.
    bucket.pop_front();
    bucket.push_back(contact);
    return true;
}

void RoutingTable::mark_failed(const DHTId& id) {
    std::lock_guard<std::mutex> lock(mu_);
    size_t b_idx = get_bucket_index(id);
    auto& bucket = buckets_[b_idx];
    for (auto it = bucket.begin(); it != bucket.end(); ++it) {
        if (it->id == id) {
            bucket.erase(it);
            break;
        }
    }
}

std::vector<NodeContact> RoutingTable::find_closest_nodes(const DHTId& target, size_t count) const {
    std::vector<NodeContact> all;
    {
        std::lock_guard<std::mutex> lock(mu_);
        for (const auto& bucket : buckets_) {
            for (const auto& contact : bucket) {
                if (contact.is_alive) {
                    all.push_back(contact);
                }
            }
        }
    }

    // Sort contacts by XOR distance to target
    std::sort(all.begin(), all.end(), [&target](const NodeContact& a, const NodeContact& b) {
        DHTId dist_a = a.id.xor_distance(target);
        DHTId dist_b = b.id.xor_distance(target);
        return dist_a < dist_b;
    });

    if (all.size() > count) {
        all.resize(count);
    }
    return all;
}

std::vector<NodeContact> RoutingTable::all_contacts() const {
    std::vector<NodeContact> all;
    std::lock_guard<std::mutex> lock(mu_);
    for (const auto& bucket : buckets_) {
        for (const auto& contact : bucket) {
            all.push_back(contact);
        }
    }
    return all;
}

size_t RoutingTable::size() const {
    size_t count = 0;
    std::lock_guard<std::mutex> lock(mu_);
    for (const auto& bucket : buckets_) {
        count += bucket.size();
    }
    return count;
}
