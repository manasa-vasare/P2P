// ============================================================================
// p2p_node.hpp - Pure Peer-to-Peer Unified Node Engine
//
// A fully decentralized node combining:
//   - Kademlia DHT routing & provider records
//   - Systematic Reed-Solomon RS(k+m, k) chunking & decoding
//   - Content-addressable storage (SHA-256)
//   - Direct P2P chunk transfers & autonomous durability repair
// ============================================================================
#pragma once

#include <atomic>
#include <cstdint>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

#include "../../third_party/mini_json.hpp"
#include "../coding/adaptive_chunker.hpp"
#include "../coding/reed_solomon.hpp"
#include "../communication/protocol.hpp"
#include "../communication/tcp_client.hpp"
#include "../communication/tcp_server.hpp"
#include "../dht/dht_id.hpp"
#include "../dht/node_contact.hpp"
#include "../dht/routing_table.hpp"
#include "../communication/udp_beacon.hpp"

// Message Type Constants for P2P DHT
namespace p2p_proto {
constexpr const char* P2P_PING               = "P2P_PING";
constexpr const char* P2P_PONG               = "P2P_PONG";
constexpr const char* P2P_FIND_NODE          = "P2P_FIND_NODE";
constexpr const char* P2P_FIND_NODE_ACK      = "P2P_FIND_NODE_ACK";
constexpr const char* P2P_STORE_MANIFEST     = "P2P_STORE_MANIFEST";
constexpr const char* P2P_STORE_MANIFEST_ACK = "P2P_STORE_MANIFEST_ACK";
constexpr const char* P2P_GET_MANIFEST       = "P2P_GET_MANIFEST";
constexpr const char* P2P_GET_MANIFEST_ACK   = "P2P_GET_MANIFEST_ACK";
constexpr const char* P2P_ANNOUNCE_SHARD     = "P2P_ANNOUNCE_SHARD";
constexpr const char* P2P_ANNOUNCE_SHARD_ACK = "P2P_ANNOUNCE_SHARD_ACK";
constexpr const char* P2P_GET_PROVIDERS      = "P2P_GET_PROVIDERS";
constexpr const char* P2P_GET_PROVIDERS_ACK  = "P2P_GET_PROVIDERS_ACK";
} // namespace p2p_proto

struct P2PConfig {
    std::string node_id_hex;
    std::string bind_ip = "0.0.0.0";
    std::string announce_ip = "127.0.0.1";
    uint16_t port = 6001;
    std::string storage_dir = "data/node";
    size_t rs_k = 2; // Data shards per stripe
    size_t rs_m = 1; // Parity shards per stripe
    bool enable_auto_repair = true;
    uint32_t repair_interval_sec = 10;
};

class P2PNode {
public:
    explicit P2PNode(const P2PConfig& config);
    ~P2PNode();

    // Start background networking and repair tasks
    bool start();
    void stop();

    // Connect to an existing node to join the P2P network
    bool bootstrap(const std::string& peer_ip, uint16_t peer_port);

    // Direct ping
    bool ping_peer(const std::string& ip, uint16_t port);

    // Publish a local file to the P2P network:
    // 1. Chunks and Reed-Solomon encodes file
    // 2. Distributes shards across closest DHT nodes
    // 3. Publishes manifest across DHT
    // Returns the file's SHA-256 root hash (content address)
    std::string publish_file(const std::string& filepath);

    // Download a file from the P2P network by hash / ID:
    // 1. Resolves manifest from DHT
    // 2. Locates providers for each shard
    // 3. Fetches >= k verified shards per stripe directly from peers
    // 4. Reconstructs missing shards via Reed-Solomon if needed
    // 5. Verifies cryptographic integrity and writes to destination
    bool download_file(const std::string& file_hash, const std::string& output_path);

    // Autonomous repair pass across locally known files
    size_t perform_scrub_and_repair();

    // Node inspection queries
    const DHTId& id() const { return self_id_; }
    uint16_t port() const { return config_.port; }
    const P2PConfig& config() const { return config_; }
    size_t known_peers_count() const { return routing_table_.size(); }
    std::vector<NodeContact> get_peers() const { return routing_table_.all_contacts(); }
    std::vector<std::string> get_local_shards() const;
    std::vector<std::string> get_published_hashes() const;
    std::map<std::string, json::Json> get_all_manifests() const;
    bool get_manifest(const std::string& file_hash, json::Json& out_manifest);

private:
    P2PConfig config_;
    DHTId self_id_;
    RoutingTable routing_table_;

    std::unique_ptr<TCPServer> server_;
    std::thread server_thread_;
    std::atomic<bool> running_{false};

    std::thread repair_thread_;
    std::thread gossip_thread_;
    std::unique_ptr<UDPBeacon> beacon_;

    std::vector<std::pair<std::string, uint16_t>> bootstrap_peers_;
    std::mutex bootstrap_mu_;

    // Local storage & DHT key-value stores
    mutable std::mutex mu_;
    std::map<std::string, json::Json> dht_manifests_; // file_hash -> manifest
    std::map<std::string, std::vector<NodeContact>> shard_providers_; // shard_id -> providers
    std::set<std::string> local_stored_shards_;

    // Dispatcher for incoming TCP requests
    bool handle_request(const json::Json& req_header,
                        const std::vector<uint8_t>& req_payload,
                        json::Json& resp_header,
                        std::vector<uint8_t>& resp_payload);

    // Storage helpers
    std::string shard_file_path(const std::string& shard_id) const;
    bool save_chunk_to_disk(const std::string& shard_id, const std::vector<uint8_t>& data);
    bool read_chunk_from_disk(const std::string& shard_id, std::vector<uint8_t>& data) const;
    void refresh_local_storage_cache();

    // Outgoing DHT RPC helpers
    bool rpc_find_node(const NodeContact& peer, const DHTId& target, std::vector<NodeContact>& out_nodes);
    bool rpc_store_manifest(const NodeContact& peer, const std::string& file_hash, const json::Json& manifest);
    bool rpc_get_manifest(const NodeContact& peer, const std::string& file_hash, json::Json& out_manifest, bool& found);
    bool rpc_announce_shard(const NodeContact& peer, const std::string& shard_id);
    bool rpc_announce_shard(const NodeContact& peer, const std::string& shard_id, const NodeContact& provider);
    bool rpc_get_providers(const NodeContact& peer, const std::string& shard_id, std::vector<NodeContact>& out_providers);
    bool rpc_store_chunk(const NodeContact& peer, const std::string& shard_id, const std::vector<uint8_t>& data);
    bool rpc_get_chunk(const NodeContact& peer, const std::string& shard_id, std::vector<uint8_t>& out_data);
};
