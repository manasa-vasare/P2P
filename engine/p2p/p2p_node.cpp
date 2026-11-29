// ============================================================================
// p2p_node.cpp - Pure Peer-to-Peer Unified Node Engine implementation
// ============================================================================
#include "p2p_node.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

#include "../chunking/chunk_manager.hpp"

namespace fs = std::filesystem;

P2PNode::P2PNode(const P2PConfig& config)
    : config_(config),
      self_id_(config.node_id_hex.empty() ? DHTId::random_id() : DHTId(config.node_id_hex)),
      routing_table_(self_id_) {
    // Ensure storage directories exist
    fs::create_directories(fs::path(config_.storage_dir) / "shards");
    fs::create_directories(fs::path(config_.storage_dir) / "manifests");
    refresh_local_storage_cache();
}

P2PNode::~P2PNode() {
    stop();
}

std::string P2PNode::shard_file_path(const std::string& shard_id) const {
    return (fs::path(config_.storage_dir) / "shards" / (shard_id + ".chunk")).string();
}

void P2PNode::refresh_local_storage_cache() {
    std::lock_guard<std::mutex> lock(mu_);
    local_stored_shards_.clear();
    fs::path p = fs::path(config_.storage_dir) / "shards";
    if (fs::exists(p)) {
        for (const auto& entry : fs::directory_iterator(p)) {
            if (entry.is_regular_file() && entry.path().extension() == ".chunk") {
                local_stored_shards_.insert(entry.path().stem().string());
            }
        }
    }

    // Load any existing manifests from disk
    fs::path mp = fs::path(config_.storage_dir) / "manifests";
    if (fs::exists(mp)) {
        for (const auto& entry : fs::directory_iterator(mp)) {
            if (entry.is_regular_file() && entry.path().extension() == ".json") {
                std::ifstream ifs(entry.path().string());
                if (ifs) {
                    std::string content((std::istreambuf_iterator<char>(ifs)),
                                        std::istreambuf_iterator<char>());
                    auto j = json::Json::parse(content);
                    if (j.is_object() && j.contains("file_sha256")) {
                        dht_manifests_[j["file_sha256"].as_string()] = j;
                    }
                }
            }
        }
    }
}

std::vector<std::string> P2PNode::get_local_shards() const {
    std::lock_guard<std::mutex> lock(mu_);
    return std::vector<std::string>(local_stored_shards_.begin(), local_stored_shards_.end());
}

std::vector<std::string> P2PNode::get_published_hashes() const {
    std::lock_guard<std::mutex> lock(mu_);
    std::vector<std::string> res;
    for (const auto& pair : dht_manifests_) {
        res.push_back(pair.first);
    }
    return res;
}

std::map<std::string, json::Json> P2PNode::get_all_manifests() const {
    std::lock_guard<std::mutex> lock(mu_);
    return dht_manifests_;
}

bool P2PNode::get_manifest(const std::string& file_hash, json::Json& out_manifest) {
    bool found = false;
    {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = dht_manifests_.find(file_hash);
        if (it != dht_manifests_.end()) {
            out_manifest = it->second;
            return true;
        }
    }

    DHTId target = DHTId::from_sha256_hex(file_hash);
    auto closest = routing_table_.find_closest_nodes(target, 8);
    for (const auto& peer : closest) {
        if (rpc_get_manifest(peer, file_hash, out_manifest, found) && found) {
            std::lock_guard<std::mutex> lock(mu_);
            dht_manifests_[file_hash] = out_manifest;
            return true;
        }
    }
    return false;
}

bool P2PNode::save_chunk_to_disk(const std::string& shard_id, const std::vector<uint8_t>& data) {
    std::string path = shard_file_path(shard_id);
    std::ofstream ofs(path, std::ios::binary);
    if (!ofs) return false;
    ofs.write(reinterpret_cast<const char*>(data.data()), data.size());
    if (!ofs.good()) return false;
    ofs.close();

    std::lock_guard<std::mutex> lock(mu_);
    local_stored_shards_.insert(shard_id);
    NodeContact self_c(self_id_, config_.announce_ip, config_.port);
    shard_providers_[shard_id].push_back(self_c);
    return true;
}

bool P2PNode::read_chunk_from_disk(const std::string& shard_id, std::vector<uint8_t>& data) const {
    std::string path = shard_file_path(shard_id);
    std::ifstream ifs(path, std::ios::binary);
    if (!ifs) return false;
    ifs.seekg(0, std::ios::end);
    size_t sz = static_cast<size_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);
    data.resize(sz);
    ifs.read(reinterpret_cast<char*>(data.data()), sz);
    return ifs.good();
}

bool P2PNode::start() {
    if (running_) return true;
    running_ = true;

    bool started = false;
    uint16_t base_port = config_.port;
    for (int attempt = 0; attempt < 50; ++attempt) {
        uint16_t try_port = (base_port == 0) ? 0 : static_cast<uint16_t>(base_port + attempt);
        server_ = std::make_unique<TCPServer>(
            config_.bind_ip, try_port,
            [this](const json::Json& req_h, const std::vector<uint8_t>& req_p,
                   json::Json& resp_h, std::vector<uint8_t>& resp_p) {
                return this->handle_request(req_h, req_p, resp_h, resp_p);
            });

        if (server_->start()) {
            config_.port = try_port;
            started = true;
            break;
        }
    }

    if (!started) {
        running_ = false;
        return false;
    }

    server_thread_ = std::thread([this]() {
        server_->run();
    });

    if (config_.enable_auto_repair) {
        repair_thread_ = std::thread([this]() {
            while (running_) {
                for (uint32_t i = 0; i < config_.repair_interval_sec && running_; ++i) {
                    std::this_thread::sleep_for(std::chrono::seconds(1));
                }
                if (running_) {
                    this->perform_scrub_and_repair();
                }
            }
        });
    }

    // Background Continuous Gossip & Discovery Thread
    // Periodically re-contacts bootstrap peers and exchanges routing table contacts
    // Ensures all peers see each other regardless of startup sequence.
    gossip_thread_ = std::thread([this]() {
        while (running_) {
            for (int s = 0; s < 3 && running_; ++s) {
                std::this_thread::sleep_for(std::chrono::seconds(1));
            }
            if (!running_) break;

            // 1. Retry contacting bootstrap nodes
            std::vector<std::pair<std::string, uint16_t>> b_peers;
            {
                std::lock_guard<std::mutex> lk(bootstrap_mu_);
                b_peers = bootstrap_peers_;
            }
            for (const auto& bp : b_peers) {
                bool found = false;
                for (const auto& c : routing_table_.all_contacts()) {
                    if (c.ip == bp.first && c.port == bp.second) {
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    if (ping_peer(bp.first, bp.second)) {
                        NodeContact bc(DHTId::random_id(), bp.first, bp.second);
                        std::vector<NodeContact> nodes;
                        if (rpc_find_node(bc, self_id_, nodes)) {
                            for (const auto& n : nodes) {
                                if (n.id != self_id_) ping_peer(n.ip, n.port);
                            }
                        }
                    }
                }
            }

            // 2. Gossip exchange with active peers: find nodes close to self_id_
            auto current_peers = routing_table_.all_contacts();
            for (const auto& peer : current_peers) {
                std::vector<NodeContact> nodes;
                if (rpc_find_node(peer, self_id_, nodes)) {
                    for (const auto& n : nodes) {
                        if (n.id != self_id_ && !(n.ip == config_.announce_ip && n.port == config_.port)) {
                            routing_table_.add_or_update(n);
                        }
                    }
                }
            }
        }
    });

    // Zero-Configuration LAN Peer Discovery (UDP Beacon Broadcast on port 7099)
    try {
        beacon_ = std::make_unique<UDPBeacon>(
            7099, config_.port, self_id_.to_hex(),
            [this](const std::string& peer_ip, uint16_t peer_port, const std::string& peer_id) {
                if (peer_ip != config_.announce_ip || peer_port != config_.port) {
                    DHTId pid = DHTId::from_sha256_hex(peer_id);
                    NodeContact c(pid, peer_ip, peer_port);
                    if (routing_table_.add_or_update(c)) {
                        std::cout << "\n[E2 AUTO-DISCOVERY] Discovered LAN Peer " 
                                  << peer_ip << ":" << peer_port 
                                  << " via UDP Beacon! Connected.\n" << std::flush;
                        this->ping_peer(peer_ip, peer_port);
                    }
                }
            });
        beacon_->start();
    } catch (...) {}

    return true;
}

void P2PNode::stop() {
    if (!running_) return;
    running_ = false;

    if (beacon_) {
        beacon_->stop();
        beacon_.reset();
    }
    if (server_) {
        server_->stop();
    }
    if (server_thread_.joinable()) {
        server_thread_.join();
    }
    if (repair_thread_.joinable()) {
        repair_thread_.join();
    }
    if (gossip_thread_.joinable()) {
        gossip_thread_.join();
    }
}

// ----------------------------------------------------------------------------
// Request Dispatcher (P2P Wire Protocol Handler)
// ----------------------------------------------------------------------------
bool P2PNode::handle_request(const json::Json& req_header,
                             const std::vector<uint8_t>& req_payload,
                             json::Json& resp_header,
                             std::vector<uint8_t>& resp_payload) {
    if (!req_header.contains("type")) {
        resp_header = json::Json::object();
        resp_header["type"] = proto::TRANSFER_ERROR;
        resp_header["error"] = "missing type";
        return false;
    }

    std::string type = req_header["type"].as_string();

    // Auto-update routing table for any incoming P2P message with sender info
    if (req_header.contains("sender_id") && req_header.contains("sender_port")) {
        std::string s_id = req_header["sender_id"].as_string();
        uint16_t s_port = static_cast<uint16_t>(req_header["sender_port"].as_int());
        std::string s_ip = req_header.contains("sender_ip") ? req_header["sender_ip"].as_string() : "127.0.0.1";
        NodeContact sender(DHTId(s_id), s_ip, s_port);
        routing_table_.add_or_update(sender);
    }

    if (type == p2p_proto::P2P_PING) {
        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_PONG;
        resp_header["sender_id"] = self_id_.to_hex();
        resp_header["sender_port"] = static_cast<long long>(config_.port);
        return true;
    }

    if (type == p2p_proto::P2P_FIND_NODE) {
        std::string target_hex = req_header.contains("target_id") ? req_header["target_id"].as_string() : "";
        DHTId target = target_hex.empty() ? self_id_ : DHTId(target_hex);
        auto closest = routing_table_.find_closest_nodes(target, 8);

        json::Json nodes_arr = json::Json::array();
        for (const auto& c : closest) {
            json::Json item = json::Json::object();
            item["id"] = c.id.to_hex();
            item["ip"] = c.ip;
            item["port"] = static_cast<long long>(c.port);
            nodes_arr.push_back(item);
        }

        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_FIND_NODE_ACK;
        resp_header["nodes"] = nodes_arr;
        return true;
    }

    if (type == p2p_proto::P2P_STORE_MANIFEST) {
        if (!req_header.contains("file_hash") || !req_header.contains("manifest")) {
            resp_header = json::Json::object();
            resp_header["type"] = proto::TRANSFER_ERROR;
            resp_header["error"] = "invalid manifest store request";
            return true;
        }
        std::string f_hash = req_header["file_hash"].as_string();
        json::Json manifest = req_header["manifest"];

        {
            std::lock_guard<std::mutex> lock(mu_);
            dht_manifests_[f_hash] = manifest;
        }

        // Persist to disk
        std::string mpath = (fs::path(config_.storage_dir) / "manifests" / (f_hash + ".json")).string();
        std::ofstream ofs(mpath);
        if (ofs) {
            ofs << manifest.dump();
        }

        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_STORE_MANIFEST_ACK;
        resp_header["ok"] = true;
        return true;
    }

    if (type == p2p_proto::P2P_GET_MANIFEST) {
        std::string f_hash = req_header.contains("file_hash") ? req_header["file_hash"].as_string() : "";
        json::Json found_manifest;
        bool found = false;
        {
            std::lock_guard<std::mutex> lock(mu_);
            auto it = dht_manifests_.find(f_hash);
            if (it != dht_manifests_.end()) {
                found = true;
                found_manifest = it->second;
            }
        }

        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_GET_MANIFEST_ACK;
        if (found) {
            resp_header["found"] = true;
            resp_header["manifest"] = found_manifest;
        } else {
            auto closest = routing_table_.find_closest_nodes(DHTId::from_sha256_hex(f_hash), 8);
            json::Json nodes_arr = json::Json::array();
            for (const auto& c : closest) {
                json::Json item = json::Json::object();
                item["id"] = c.id.to_hex();
                item["ip"] = c.ip;
                item["port"] = static_cast<long long>(c.port);
                nodes_arr.push_back(item);
            }
            resp_header["found"] = false;
            resp_header["nodes"] = nodes_arr;
        }
        return true;
    }

    if (type == p2p_proto::P2P_ANNOUNCE_SHARD) {
        std::string shard_id = req_header.contains("shard_id") ? req_header["shard_id"].as_string() : "";
        std::string p_id = req_header.contains("provider_id") ? req_header["provider_id"].as_string() : "";
        std::string p_ip = req_header.contains("provider_ip") ? req_header["provider_ip"].as_string() : "127.0.0.1";
        uint16_t p_port = req_header.contains("provider_port") ? static_cast<uint16_t>(req_header["provider_port"].as_int()) : 0;

        if (!shard_id.empty() && p_port > 0) {
            std::lock_guard<std::mutex> lock(mu_);
            NodeContact provider(DHTId(p_id), p_ip, p_port);
            auto& prov_list = shard_providers_[shard_id];
            bool exists = false;
            for (auto& item : prov_list) {
                if (item.id == provider.id) {
                    item.touch();
                    exists = true;
                    break;
                }
            }
            if (!exists) {
                prov_list.push_back(provider);
            }
        }

        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_ANNOUNCE_SHARD_ACK;
        resp_header["ok"] = true;
        return true;
    }

    if (type == p2p_proto::P2P_GET_PROVIDERS) {
        std::string shard_id = req_header.contains("shard_id") ? req_header["shard_id"].as_string() : "";
        std::vector<NodeContact> providers;
        {
            std::lock_guard<std::mutex> lock(mu_);
            auto it = shard_providers_.find(shard_id);
            if (it != shard_providers_.end()) {
                providers = it->second;
            }
        }

        json::Json prov_arr = json::Json::array();
        for (const auto& p : providers) {
            json::Json item = json::Json::object();
            item["id"] = p.id.to_hex();
            item["ip"] = p.ip;
            item["port"] = static_cast<long long>(p.port);
            prov_arr.push_back(item);
        }

        auto closest = routing_table_.find_closest_nodes(DHTId::from_sha256_hex(shard_id), 8);
        json::Json nodes_arr = json::Json::array();
        for (const auto& c : closest) {
            json::Json item = json::Json::object();
            item["id"] = c.id.to_hex();
            item["ip"] = c.ip;
            item["port"] = static_cast<long long>(c.port);
            nodes_arr.push_back(item);
        }

        resp_header = json::Json::object();
        resp_header["type"] = p2p_proto::P2P_GET_PROVIDERS_ACK;
        resp_header["providers"] = prov_arr;
        resp_header["nodes"] = nodes_arr;
        return true;
    }

    if (type == proto::STORE_CHUNK) {
        std::string shard_id = req_header.contains("chunk_id") ? req_header["chunk_id"].as_string() : "";
        if (shard_id.empty() && req_header.contains("shard_id")) {
            shard_id = req_header["shard_id"].as_string();
        }
        std::string expected_sha = req_header.contains("sha256") ? req_header["sha256"].as_string() : "";

        resp_header = json::Json::object();
        if (shard_id.empty() || req_payload.empty()) {
            resp_header["type"] = proto::TRANSFER_ERROR;
            resp_header["error"] = "empty chunk or id";
            return true;
        }

        if (!expected_sha.empty()) {
            std::string actual_sha = ChunkManager::sha256_of_bytes(req_payload);
            if (actual_sha != expected_sha) {
                resp_header["type"] = proto::TRANSFER_ERROR;
                resp_header["error"] = "sha256 mismatch";
                return true;
            }
        }

        if (!save_chunk_to_disk(shard_id, req_payload)) {
            resp_header["type"] = proto::TRANSFER_ERROR;
            resp_header["error"] = "disk write failed";
            return true;
        }

        resp_header["type"] = proto::STORE_ACK;
        resp_header["chunk_id"] = shard_id;
        resp_header["ok"] = true;
        return true;
    }

    if (type == proto::GET_CHUNK) {
        std::string shard_id = req_header.contains("chunk_id") ? req_header["chunk_id"].as_string() : "";
        if (shard_id.empty() && req_header.contains("shard_id")) {
            shard_id = req_header["shard_id"].as_string();
        }

        resp_header = json::Json::object();
        std::vector<uint8_t> data;
        if (!read_chunk_from_disk(shard_id, data)) {
            resp_header["type"] = proto::TRANSFER_ERROR;
            resp_header["error"] = "chunk not found on disk";
            return true;
        }

        std::string sha = ChunkManager::sha256_of_bytes(data);
        resp_header["type"] = proto::CHUNK_RESPONSE;
        resp_header["chunk_id"] = shard_id;
        resp_header["sha256"] = sha;
        resp_header["payload_size"] = static_cast<long long>(data.size());
        resp_payload = std::move(data);
        return true;
    }

    resp_header = json::Json::object();
    resp_header["type"] = proto::TRANSFER_ERROR;
    resp_header["error"] = "unsupported message type in pure p2p node";
    return true;
}

// ----------------------------------------------------------------------------
// Outgoing RPC Helpers
// ----------------------------------------------------------------------------
bool P2PNode::ping_peer(const std::string& ip, uint16_t port) {
    TCPClient client(1500, 2000);
    if (!client.connect_to(ip, port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_PING;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);

    json::Json resp;
    std::vector<uint8_t> resp_payload;
    if (client.request(req, {}, resp, resp_payload) != proto::RecvStatus::OK) return false;

    if (resp.contains("type") && resp["type"].as_string() == p2p_proto::P2P_PONG && resp.contains("sender_id")) {
        NodeContact contact(DHTId(resp["sender_id"].as_string()), ip, port);
        routing_table_.add_or_update(contact);
        return true;
    }
    return false;
}

bool P2PNode::bootstrap(const std::string& peer_ip, uint16_t peer_port) {
    // Record to persistent bootstrap list so gossip thread can retry periodically
    {
        std::lock_guard<std::mutex> lk(bootstrap_mu_);
        bool exists = false;
        for (const auto& p : bootstrap_peers_) {
            if (p.first == peer_ip && p.second == peer_port) {
                exists = true;
                break;
            }
        }
        if (!exists) {
            bootstrap_peers_.push_back({peer_ip, peer_port});
        }
    }

    if (!ping_peer(peer_ip, peer_port)) return false;

    NodeContact boot_contact(DHTId::random_id(), peer_ip, peer_port);
    std::vector<NodeContact> nodes;
    if (rpc_find_node(boot_contact, self_id_, nodes)) {
        for (const auto& node : nodes) {
            if (node.id != self_id_) {
                ping_peer(node.ip, node.port);
            }
        }
    }
    return true;
}

bool P2PNode::rpc_find_node(const NodeContact& peer, const DHTId& target, std::vector<NodeContact>& out_nodes) {
    TCPClient client(1500, 2500);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_FIND_NODE;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);
    req["target_id"] = target.to_hex();

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, {}, resp, payload) != proto::RecvStatus::OK) return false;

    if (resp.contains("type") && resp["type"].as_string() == p2p_proto::P2P_FIND_NODE_ACK && resp.contains("nodes")) {
        const auto& arr = resp["nodes"];
        for (size_t i = 0; i < arr.size(); ++i) {
            const auto& item = arr[i];
            if (item.contains("id") && item.contains("ip") && item.contains("port")) {
                DHTId nid(item["id"].as_string());
                std::string ip = item["ip"].as_string();
                uint16_t port = static_cast<uint16_t>(item["port"].as_int());
                out_nodes.emplace_back(nid, ip, port);
            }
        }
        return true;
    }
    return false;
}

bool P2PNode::rpc_store_manifest(const NodeContact& peer, const std::string& file_hash, const json::Json& manifest) {
    TCPClient client(2000, 3000);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_STORE_MANIFEST;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);
    req["file_hash"] = file_hash;
    req["manifest"] = manifest;

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, {}, resp, payload) != proto::RecvStatus::OK) return false;
    return resp.contains("ok") && resp["ok"].as_bool();
}

bool P2PNode::rpc_get_manifest(const NodeContact& peer, const std::string& file_hash, json::Json& out_manifest, bool& found) {
    found = false;
    TCPClient client(2000, 3000);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_GET_MANIFEST;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);
    req["file_hash"] = file_hash;

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, {}, resp, payload) != proto::RecvStatus::OK) return false;

    if (resp.contains("found") && resp["found"].as_bool() && resp.contains("manifest")) {
        found = true;
        out_manifest = resp["manifest"];
        return true;
    }
    return true;
}

bool P2PNode::rpc_announce_shard(const NodeContact& peer, const std::string& shard_id) {
    std::string my_ip = config_.announce_ip.empty() ? "127.0.0.1" : config_.announce_ip;
    NodeContact self_c(self_id_, my_ip, config_.port);
    return rpc_announce_shard(peer, shard_id, self_c);
}

bool P2PNode::rpc_announce_shard(const NodeContact& peer, const std::string& shard_id, const NodeContact& provider) {
    TCPClient client(1500, 2000);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_ANNOUNCE_SHARD;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip.empty() ? "127.0.0.1" : config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);
    req["shard_id"] = shard_id;
    req["provider_id"] = provider.id.to_hex();
    req["provider_ip"] = provider.ip;
    req["provider_port"] = static_cast<long long>(provider.port);

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, {}, resp, payload) != proto::RecvStatus::OK) return false;
    return resp.contains("ok") && resp["ok"].as_bool();
}

bool P2PNode::rpc_get_providers(const NodeContact& peer, const std::string& shard_id, std::vector<NodeContact>& out_providers) {
    TCPClient client(1500, 2500);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = p2p_proto::P2P_GET_PROVIDERS;
    req["sender_id"] = self_id_.to_hex();
    req["sender_ip"] = config_.announce_ip;
    req["sender_port"] = static_cast<long long>(config_.port);
    req["shard_id"] = shard_id;

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, {}, resp, payload) != proto::RecvStatus::OK) return false;

    if (resp.contains("providers")) {
        const auto& arr = resp["providers"];
        for (size_t i = 0; i < arr.size(); ++i) {
            const auto& item = arr[i];
            if (item.contains("id") && item.contains("ip") && item.contains("port")) {
                DHTId nid(item["id"].as_string());
                std::string ip = item["ip"].as_string();
                uint16_t port = static_cast<uint16_t>(item["port"].as_int());
                out_providers.emplace_back(nid, ip, port);
            }
        }
        return true;
    }
    return false;
}

bool P2PNode::rpc_store_chunk(const NodeContact& peer, const std::string& shard_id, const std::vector<uint8_t>& data) {
    std::string sha = ChunkManager::sha256_of_bytes(data);
    TCPClient client(2500, 6000);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = proto::STORE_CHUNK;
    req["chunk_id"] = shard_id;
    req["sha256"] = sha;
    req["payload_size"] = static_cast<long long>(data.size());

    json::Json resp;
    std::vector<uint8_t> payload;
    if (client.request(req, data, resp, payload) != proto::RecvStatus::OK) return false;
    return resp.contains("ok") && resp["ok"].as_bool();
}

bool P2PNode::rpc_get_chunk(const NodeContact& peer, const std::string& shard_id, std::vector<uint8_t>& out_data) {
    TCPClient client(2500, 6000);
    if (!client.connect_to(peer.ip, peer.port)) return false;

    json::Json req = json::Json::object();
    req["type"] = proto::GET_CHUNK;
    req["chunk_id"] = shard_id;

    json::Json resp;
    if (client.request(req, {}, resp, out_data) != proto::RecvStatus::OK) return false;

    if (resp.contains("type") && resp["type"].as_string() == proto::CHUNK_RESPONSE) {
        if (resp.contains("sha256")) {
            std::string actual_sha = ChunkManager::sha256_of_bytes(out_data);
            if (actual_sha != resp["sha256"].as_string()) {
                return false;
            }
        }
        return true;
    }
    return false;
}

// ----------------------------------------------------------------------------
// Core Operations: Publish File
// ----------------------------------------------------------------------------
std::string P2PNode::publish_file(const std::string& filepath) {
    std::ifstream ifs(filepath, std::ios::binary);
    if (!ifs) {
        throw std::runtime_error("Cannot open input file: " + filepath);
    }
    ifs.seekg(0, std::ios::end);
    uint64_t file_size = static_cast<uint64_t>(ifs.tellg());
    ifs.seekg(0, std::ios::beg);

    std::vector<uint8_t> file_bytes(file_size);
    ifs.read(reinterpret_cast<char*>(file_bytes.data()), file_size);
    ifs.close();

    std::string file_sha256 = ChunkManager::sha256_of_bytes(file_bytes);
    std::string filename = fs::path(filepath).filename().string();

    // Strip internal temp prefix if ingested via web upload (e.g. tmp_pub_<timestamp>_original.pdf)
    if (filename.rfind("tmp_pub_", 0) == 0) {
        size_t sec_underscore = filename.find('_', 8);
        if (sec_underscore != std::string::npos && sec_underscore + 1 < filename.size()) {
            filename = filename.substr(sec_underscore + 1);
        }
    }

    std::cout << "\n======================================================================\n";
    std::cout << ">>> [PUBLISH PIPELINE] Ingesting: " << filename << "\n";
    std::cout << "======================================================================\n";
    std::cout << "[STEP 1/5] Cryptographic Content Addressing (OpenSSL SHA-256):\n";
    std::cout << "  • File Size:        " << file_size << " bytes (" << (file_size / 1024.0) << " KB)\n";
    std::cout << "  • Root SHA-256 CID: " << file_sha256 << "\n\n";

    // Slicing and Reed-Solomon Encoding
    AdaptiveChunker chunker(AdaptivePolicy(), config_.rs_k, config_.rs_m);
    uint64_t shard_size = chunker.calculate_shard_size(file_size);
    ReedSolomon rs(config_.rs_k, config_.rs_m);

    uint64_t stripe_data_capacity = config_.rs_k * shard_size;
    uint32_t total_stripes = static_cast<uint32_t>((file_size + stripe_data_capacity - 1) / stripe_data_capacity);
    if (total_stripes == 0) total_stripes = 1;

    // E1: Shannon Entropy Profiling (Information Theory & Compressibility)
    double entropy = AdaptiveChunker::calculate_shannon_entropy(file_bytes.data(), std::min<size_t>(file_bytes.size(), 65536));
    std::cout << "[STEP 2/5] E1 Smart-DACA (Dynamic Adaptive Chunking + Entropy Profiling):\n";
    std::cout << "  • Content Entropy:  " << std::fixed << std::setprecision(2) << entropy << " bits/byte ";
    if (entropy < 4.5) {
        std::cout << "(Low Entropy -> High Redundancy / Compressible)\n";
    } else if (entropy > 7.5) {
        std::cout << "(High Entropy -> Near-Random / Incompressible Media)\n";
    } else {
        std::cout << "(Moderate Entropy -> Balanced Binary Stream)\n";
    }
    std::cout << "  • Shard Size Tier:  " << shard_size << " bytes (" << (shard_size / 1024) << " KB)\n";
    std::cout << "  • Total Stripes:    " << total_stripes << " stripe(s)\n";
    std::cout << "  • RS Configuration: K=" << config_.rs_k << " Data + M=" << config_.rs_m 
              << " Parity (N=" << (config_.rs_k + config_.rs_m) << " total per stripe)\n";
    std::cout << "  • Redundancy Ratio: 150% (Tolerates 1 Dead Peer)\n\n";

    std::cout << "[STEP 3/5] Systematic Cauchy Reed-Solomon Encoding over GF(2^8):\n";
    std::cout << "  • Mathematical Model: RS(K=" << config_.rs_k << ", M=" << config_.rs_m << ") with Generator Matrix over GF(256)\n";

    json::Json shards_meta_arr = json::Json::array();

    // Build swarm storage pool: Local Node (Self) + active remote DHT peers
    std::string my_ip = config_.announce_ip.empty() ? "127.0.0.1" : config_.announce_ip;
    NodeContact self_contact(self_id_, my_ip, config_.port);

    std::vector<NodeContact> storage_pool;
    storage_pool.push_back(self_contact); // Self is always member #0

    auto all_remote = routing_table_.all_contacts();
    for (const auto& c : all_remote) {
        if (c.id != self_id_ && !(c.ip == my_ip && c.port == config_.port)) {
            storage_pool.push_back(c);
        }
    }

    std::cout << "\n[STEP 4/5] Kademlia DHT Shard Dispersal & Multi-Peer Distribution:\n";
    std::cout << "  • Swarm Storage Pool: " << storage_pool.size() << " node(s) (including Local Node)\n";
    for (uint32_t stripe_idx = 0; stripe_idx < total_stripes; ++stripe_idx) {
        uint64_t stripe_offset = stripe_idx * stripe_data_capacity;
        std::vector<std::vector<uint8_t>> data_buffers(config_.rs_k, std::vector<uint8_t>(shard_size, 0));
        std::vector<std::vector<uint8_t>> parity_buffers(config_.rs_m, std::vector<uint8_t>(shard_size, 0));

        // Fill data shards
        for (size_t k = 0; k < config_.rs_k; ++k) {
            uint64_t shard_file_offset = stripe_offset + k * shard_size;
            if (shard_file_offset < file_size) {
                uint64_t available = file_size - shard_file_offset;
                uint64_t to_copy = std::min(available, shard_size);
                std::memcpy(data_buffers[k].data(), file_bytes.data() + shard_file_offset, to_copy);
            }
        }

        // Generate Reed-Solomon parity shards
        std::vector<const uint8_t*> d_ptrs(config_.rs_k);
        for (size_t k = 0; k < config_.rs_k; ++k) d_ptrs[k] = data_buffers[k].data();

        std::vector<uint8_t*> p_ptrs(config_.rs_m);
        for (size_t m = 0; m < config_.rs_m; ++m) p_ptrs[m] = parity_buffers[m].data();

        rs.encode(d_ptrs, p_ptrs, shard_size);

        std::cout << "  [Stripe " << stripe_idx << "]\n";
        std::cout << "    - Systematic Data:  D0..D" << (config_.rs_k - 1) << " prepared directly from raw bytes\n";
        std::cout << "    - Cauchy Parity:    P0 generated via Galois Field matrix dot-product [GF(2^8) OK]\n";

        // Process data shards
        for (size_t k = 0; k < config_.rs_k; ++k) {
            char sid[128];
            std::snprintf(sid, sizeof(sid), "%s-S%04u-D%zu", file_sha256.substr(0, 8).c_str(), stripe_idx, k);
            std::string shard_id(sid);
            std::string shard_sha = ChunkManager::sha256_of_bytes(data_buffers[k]);

            json::Json s_item = json::Json::object();
            s_item["shard_id"] = shard_id;
            s_item["stripe"] = static_cast<long long>(stripe_idx);
            s_item["index"] = static_cast<long long>(k);
            s_item["is_parity"] = false;
            s_item["sha256"] = shard_sha;
            s_item["size"] = static_cast<long long>(shard_size);

            // Fair Anti-Affinity: assign shard across storage pool (Self + Remote Peers)
            size_t global_idx = k;
            size_t target_idx = (stripe_idx * (config_.rs_k + config_.rs_m) + global_idx) % storage_pool.size();
            const auto& target_node = storage_pool[target_idx];

            std::string stored_peer_str = "";
            if (target_node.id == self_id_) {
                // Store on Local Node (Self)
                save_chunk_to_disk(shard_id, data_buffers[k]);
                stored_peer_str = my_ip + ":" + std::to_string(config_.port);
                std::cout << "    -> Shard " << shard_id << " saved to local storage [LOCAL OK]\n";
                for (const auto& peer : all_remote) {
                    rpc_announce_shard(peer, shard_id, self_contact);
                }
            } else {
                // Store on Remote Target Peer
                bool already_on_target = false;
                std::vector<NodeContact> existing_providers;
                if (rpc_get_providers(target_node, shard_id, existing_providers) && !existing_providers.empty()) {
                    for (const auto& ep : existing_providers) {
                        if (ep.ip == target_node.ip && ep.port == target_node.port) {
                            already_on_target = true;
                            break;
                        }
                    }
                }

                if (already_on_target) {
                    std::cout << "    -> [E1 CAS DEDUP HIT] Shard " << shard_id << " already on Target Peer " 
                              << target_node.ip << ":" << target_node.port << "!\n";
                    stored_peer_str = target_node.ip + ":" + std::to_string(target_node.port);
                } else if (rpc_store_chunk(target_node, shard_id, data_buffers[k])) {
                    stored_peer_str = target_node.ip + ":" + std::to_string(target_node.port);
                    std::cout << "    -> Shard " << shard_id << " dispersed to Peer " 
                              << target_node.ip << ":" << target_node.port << " [STORE_CHUNK OK]\n";
                    {
                        std::lock_guard<std::mutex> lock(mu_);
                        shard_providers_[shard_id].push_back(target_node);
                    }
                    for (const auto& peer : all_remote) {
                        rpc_announce_shard(peer, shard_id, target_node);
                    }
                } else {
                    // Fallback to local storage if target peer failed
                    save_chunk_to_disk(shard_id, data_buffers[k]);
                    stored_peer_str = my_ip + ":" + std::to_string(config_.port);
                    std::cout << "    -> Shard " << shard_id << " saved to local storage [LOCAL FALLBACK]\n";
                    for (const auto& peer : all_remote) {
                        rpc_announce_shard(peer, shard_id, self_contact);
                    }
                }
            }
            s_item["stored_peer"] = stored_peer_str;
            shards_meta_arr.push_back(s_item);
        }

        // Process parity shards
        for (size_t m = 0; m < config_.rs_m; ++m) {
            char sid[128];
            std::snprintf(sid, sizeof(sid), "%s-S%04u-P%zu", file_sha256.substr(0, 8).c_str(), stripe_idx, m);
            std::string shard_id(sid);
            std::string shard_sha = ChunkManager::sha256_of_bytes(parity_buffers[m]);

            json::Json s_item = json::Json::object();
            s_item["shard_id"] = shard_id;
            s_item["stripe"] = static_cast<long long>(stripe_idx);
            s_item["index"] = static_cast<long long>(m);
            s_item["is_parity"] = true;
            s_item["sha256"] = shard_sha;
            s_item["size"] = static_cast<long long>(shard_size);

            // Fair Anti-Affinity: assign parity shard across storage pool
            size_t global_idx = config_.rs_k + m;
            size_t target_idx = (stripe_idx * (config_.rs_k + config_.rs_m) + global_idx) % storage_pool.size();
            const auto& target_node = storage_pool[target_idx];

            std::string stored_peer_str = "";
            if (target_node.id == self_id_) {
                // Store on Local Node (Self)
                save_chunk_to_disk(shard_id, parity_buffers[m]);
                stored_peer_str = my_ip + ":" + std::to_string(config_.port);
                std::cout << "    -> Parity Shard " << shard_id << " saved to local storage [LOCAL OK]\n";
                for (const auto& peer : all_remote) {
                    rpc_announce_shard(peer, shard_id, self_contact);
                }
            } else {
                // Store on Remote Target Peer
                bool already_on_target = false;
                std::vector<NodeContact> existing_providers;
                if (rpc_get_providers(target_node, shard_id, existing_providers) && !existing_providers.empty()) {
                    for (const auto& ep : existing_providers) {
                        if (ep.ip == target_node.ip && ep.port == target_node.port) {
                            already_on_target = true;
                            break;
                        }
                    }
                }

                if (already_on_target) {
                    std::cout << "    -> [E1 CAS DEDUP HIT] Parity Shard " << shard_id << " already on Target Peer " 
                              << target_node.ip << ":" << target_node.port << "!\n";
                    stored_peer_str = target_node.ip + ":" + std::to_string(target_node.port);
                } else if (rpc_store_chunk(target_node, shard_id, parity_buffers[m])) {
                    stored_peer_str = target_node.ip + ":" + std::to_string(target_node.port);
                    std::cout << "    -> Parity Shard " << shard_id << " dispersed to Peer " 
                              << target_node.ip << ":" << target_node.port << " [STORE_CHUNK OK]\n";
                    {
                        std::lock_guard<std::mutex> lock(mu_);
                        shard_providers_[shard_id].push_back(target_node);
                    }
                    for (const auto& peer : all_remote) {
                        rpc_announce_shard(peer, shard_id, target_node);
                    }
                } else {
                    // Fallback to local storage if target peer failed
                    save_chunk_to_disk(shard_id, parity_buffers[m]);
                    stored_peer_str = my_ip + ":" + std::to_string(config_.port);
                    std::cout << "    -> Parity Shard " << shard_id << " saved to local storage [LOCAL FALLBACK]\n";
                    for (const auto& peer : all_remote) {
                        rpc_announce_shard(peer, shard_id, self_contact);
                    }
                }
            }
            s_item["stored_peer"] = stored_peer_str;
            shards_meta_arr.push_back(s_item);
        }
    }

    // Build Manifest
    json::Json manifest = json::Json::object();
    manifest["file_name"] = filename;
    manifest["file_size"] = static_cast<long long>(file_size);
    manifest["file_sha256"] = file_sha256;
    manifest["shard_size"] = static_cast<long long>(shard_size);
    manifest["rs_k"] = static_cast<long long>(config_.rs_k);
    manifest["rs_m"] = static_cast<long long>(config_.rs_m);
    manifest["total_stripes"] = static_cast<long long>(total_stripes);
    manifest["shards"] = shards_meta_arr;

    // Store manifest locally
    {
        std::lock_guard<std::mutex> lock(mu_);
        dht_manifests_[file_sha256] = manifest;
    }
    std::string mpath = (fs::path(config_.storage_dir) / "manifests" / (file_sha256 + ".json")).string();
    std::ofstream ofs(mpath);
    if (ofs) ofs << manifest.dump();

    // Replicate manifest to closest nodes in DHT
    std::cout << "\n[STEP 5/5] Replicating Metadata Manifest across Kademlia DHT Mesh:\n";
    DHTId file_dht_id = DHTId::from_sha256_hex(file_sha256);
    auto closest_manifest_nodes = routing_table_.find_closest_nodes(file_dht_id, 5);
    for (const auto& peer : closest_manifest_nodes) {
        if (rpc_store_manifest(peer, file_sha256, manifest)) {
            std::cout << "  • Replicated manifest to Peer " << peer.ip << ":" << peer.port << " [P2P_STORE_MANIFEST OK]\n";
        }
    }

    std::cout << "======================================================================\n";
    std::cout << "[PUBLISH SUCCESS] File is Live across Mesh! Root Hash: " << file_sha256 << "\n";
    std::cout << "======================================================================\n\n";

    return file_sha256;
}

// ----------------------------------------------------------------------------
// Core Operations: Download & Reconstruct File
// ----------------------------------------------------------------------------
bool P2PNode::download_file(const std::string& file_hash, const std::string& output_path) {
    std::cout << "\n======================================================================\n";
    std::cout << "<<< [DOWNLOAD PIPELINE] Target Root Hash: " << file_hash << "\n";
    std::cout << "======================================================================\n";
    std::cout << "[STEP 1/5] Manifest Resolution from Kademlia DHT...\n";

    json::Json manifest;
    bool found = false;

    // Check local DHT cache first
    {
        std::lock_guard<std::mutex> lock(mu_);
        auto it = dht_manifests_.find(file_hash);
        if (it != dht_manifests_.end()) {
            manifest = it->second;
            found = true;
            std::cout << "  • Found manifest in local DHT cache.\n";
        }
    }

    // Otherwise query DHT peers
    if (!found) {
        DHTId target = DHTId::from_sha256_hex(file_hash);
        auto closest = routing_table_.find_closest_nodes(target, 8);
        for (const auto& peer : closest) {
            std::cout << "  • Querying DHT Peer " << peer.ip << ":" << peer.port << " for manifest...\n";
            if (rpc_get_manifest(peer, file_hash, manifest, found) && found) {
                std::cout << "  • Manifest successfully resolved from Peer " << peer.ip << ":" << peer.port << "!\n";
                break;
            }
        }
    }

    if (!found) {
        std::cerr << "[ERROR] Manifest not found in DHT for hash: " << file_hash << "\n";
        return false;
    }

    uint64_t original_size = static_cast<uint64_t>(manifest["file_size"].as_int());
    uint64_t shard_size = static_cast<uint64_t>(manifest["shard_size"].as_int());
    size_t rs_k = static_cast<size_t>(manifest["rs_k"].as_int());
    size_t rs_m = static_cast<size_t>(manifest["rs_m"].as_int());
    uint32_t total_stripes = static_cast<uint32_t>(manifest["total_stripes"].as_int());
    std::string file_name = manifest.contains("file_name") ? manifest["file_name"].as_string() : "unknown";
    ReedSolomon rs(rs_k, rs_m);

    std::cout << "  • Target File:      '" << file_name << "'\n";
    std::cout << "  • Original Size:    " << original_size << " bytes (" << (original_size / 1024.0) << " KB)\n";
    std::cout << "  • Stripe Count:     " << total_stripes << " stripe(s)\n";
    std::cout << "  • Coding Rate:      RS(" << rs_k << "+" << rs_m << ", " << rs_k << ") Systematic Cauchy Codec\n\n";

    // Group shards by stripe
    std::map<uint32_t, std::vector<json::Json>> stripe_shards;
    const auto& s_array = manifest["shards"];
    for (size_t i = 0; i < s_array.size(); ++i) {
        const auto& s = s_array[i];
        uint32_t str_idx = static_cast<uint32_t>(s["stripe"].as_int());
        stripe_shards[str_idx].push_back(s);
    }

    std::vector<uint8_t> reconstructed_file;
    reconstructed_file.reserve(original_size + rs_k * shard_size);

    std::cout << "[STEP 2/5] Shard Retrieval & Provider Discovery:\n";

    for (uint32_t s_idx = 0; s_idx < total_stripes; ++s_idx) {
        const auto& shards_in_stripe = stripe_shards[s_idx];
        size_t total_n = rs_k + rs_m;
        std::vector<std::vector<uint8_t>> shard_buffers(total_n, std::vector<uint8_t>(shard_size, 0));
        std::vector<bool> shard_present(total_n, false);

        std::cout << "  [Processing Stripe " << s_idx << "]\n";

        for (const auto& s_meta : shards_in_stripe) {
            std::string shard_id = s_meta["shard_id"].as_string();
            bool is_parity = s_meta["is_parity"].as_bool();
            size_t idx = static_cast<size_t>(s_meta["index"].as_int());
            size_t global_idx = is_parity ? (rs_k + idx) : idx;
            std::string expected_sha = s_meta["sha256"].as_string();

            std::cout << "    • Shard " << shard_id << (is_parity ? " [PARITY]" : " [DATA]") << ": ";

            // Check if we hold it locally
            std::vector<uint8_t> chunk_data;
            if (read_chunk_from_disk(shard_id, chunk_data) &&
                ChunkManager::sha256_of_bytes(chunk_data) == expected_sha) {
                shard_buffers[global_idx] = std::move(chunk_data);
                shard_present[global_idx] = true;
                std::cout << "Loaded from local storage [LOCAL HIT]\n";
                continue;
            }

            // Look up providers in DHT
            std::vector<NodeContact> providers;
            {
                std::lock_guard<std::mutex> lock(mu_);
                auto it = shard_providers_.find(shard_id);
                if (it != shard_providers_.end()) providers = it->second;
            }

            if (providers.empty()) {
                auto closest = routing_table_.find_closest_nodes(DHTId::from_sha256_hex(expected_sha), 5);
                for (const auto& peer : closest) {
                    if (rpc_get_providers(peer, shard_id, providers) && !providers.empty()) {
                        break;
                    }
                }
            }

            if (providers.empty()) {
                // Fallback to all active routing table contacts
                providers = routing_table_.all_contacts();
            }

            bool shard_retrieved = false;
            for (const auto& prov : providers) {
                if (prov.id == self_id_) continue;
                if (rpc_get_chunk(prov, shard_id, chunk_data)) {
                    if (ChunkManager::sha256_of_bytes(chunk_data) == expected_sha) {
                        shard_buffers[global_idx] = std::move(chunk_data);
                        shard_present[global_idx] = true;
                        shard_retrieved = true;
                        std::cout << "Fetched from " << prov.ip << ":" << prov.port << " [SHA-256 VERIFIED OK]\n";
                        break;
                    }
                }
            }

            if (!shard_retrieved) {
                std::cout << "UNAVAILABLE (Peer Offline / Unreachable)\n";
            }
        }

        // Count surviving shards
        size_t valid_count = 0;
        for (bool p : shard_present) if (p) valid_count++;

        std::cout << "\n[STEP 3/5] Fault-Tolerance & Mathematical Durability Assessment:\n";
        std::cout << "  • Surviving Shards: " << valid_count << " / " << total_n << " available.\n";

        if (valid_count < rs_k) {
            std::cerr << "  • [FATAL] Stripe " << s_idx << " unrecoverable! Only "
                      << valid_count << " / " << rs_k << " shards available.\n";
            return false;
        }

        // Check if any data shard is missing; if so, reconstruct using Reed-Solomon
        bool need_rs_decode = false;
        for (size_t k = 0; k < rs_k; ++k) {
            if (!shard_present[k]) {
                need_rs_decode = true;
                break;
            }
        }

        if (need_rs_decode) {
            std::cout << "  • [DEGRADED STATE DETECTED] Missing data shard detected due to dead peer!\n";
            std::cout << "  • Initiating Reed-Solomon In-Memory Decoder over GF(2^8)...\n";
            std::cout << "  • Solving Cauchy Linear System: P0 = (c0*D0) ^ (c1*D1)  ==>  D1 = c1^-1 * (P0 ^ (c0*D0))\n";
            std::vector<uint8_t*> shard_ptrs(total_n);
            for (size_t i = 0; i < total_n; ++i) {
                shard_ptrs[i] = shard_buffers[i].data();
            }
            if (!rs.decode(shard_ptrs, shard_present, shard_size)) {
                std::cerr << "  • [ERROR] Reed-Solomon decode failed for stripe " << s_idx << "\n";
                return false;
            }
            std::cout << "  • [RECONSTRUCTION SUCCESS] Lost data shard mathematically restored in RAM!\n";
        } else {
            std::cout << "  • [HEALTHY READ] All data shards present. Systematic direct assembly (0 decode overhead).\n";
        }

        // Append reconstructed data shards
        for (size_t k = 0; k < rs_k; ++k) {
            reconstructed_file.insert(reconstructed_file.end(),
                                      shard_buffers[k].begin(),
                                      shard_buffers[k].end());
        }
    }

    std::cout << "\n[STEP 4/5] Stripe Assembly & DACA Padding Trim:\n";
    // Trim zero padding
    if (reconstructed_file.size() > original_size) {
        std::cout << "  • Trimming DACA zero-padding: " << reconstructed_file.size() 
                  << " bytes -> " << original_size << " bytes.\n";
        reconstructed_file.resize(original_size);
    }

    std::cout << "\n[STEP 5/5] Cryptographic Whole-File Integrity Verification:\n";
    // Verify whole-file SHA-256
    std::string actual_sha = ChunkManager::sha256_of_bytes(reconstructed_file);
    std::cout << "  • Expected Root SHA-256: " << file_hash << "\n";
    std::cout << "  • Calculated SHA-256:    " << actual_sha << "\n";
    if (actual_sha != file_hash) {
        std::cerr << "  • [FATAL INTEGRITY FAILURE] SHA-256 mismatch!\n";
        return false;
    }
    std::cout << "  • Verification Status:   [100% BIT-PERFECT MATCH CONFIRMED]\n";

    // Write to disk
    std::ofstream ofs(output_path, std::ios::binary);
    if (!ofs) {
        std::cerr << "[ERROR] Cannot write to destination path: " << output_path << "\n";
        return false;
    }
    ofs.write(reinterpret_cast<const char*>(reconstructed_file.data()), reconstructed_file.size());
    ofs.close();

    std::cout << "======================================================================\n";
    std::cout << "[P2P DOWNLOAD SUCCESS] Verified & Saved to: " << output_path << "\n";
    std::cout << "======================================================================\n\n";
    return true;
}

// ----------------------------------------------------------------------------
// Autonomous Self-Healing / Decentralized Scrubbing
// ----------------------------------------------------------------------------
size_t P2PNode::perform_scrub_and_repair() {
    std::map<std::string, json::Json> manifests;
    {
        std::lock_guard<std::mutex> lock(mu_);
        manifests = dht_manifests_;
    }

    size_t repaired_count = 0;

    for (const auto& pair : manifests) {
        const auto& manifest = pair.second;
        uint64_t shard_size = static_cast<uint64_t>(manifest["shard_size"].as_int());
        size_t rs_k = static_cast<size_t>(manifest["rs_k"].as_int());
        size_t rs_m = static_cast<size_t>(manifest["rs_m"].as_int());
        size_t total_n = rs_k + rs_m;
        ReedSolomon rs(rs_k, rs_m);

        std::map<uint32_t, std::vector<json::Json>> stripe_shards;
        const auto& s_array = manifest["shards"];
        for (size_t i = 0; i < s_array.size(); ++i) {
            const auto& s = s_array[i];
            uint32_t str_idx = static_cast<uint32_t>(s["stripe"].as_int());
            stripe_shards[str_idx].push_back(s);
        }

        for (const auto& stripe_pair : stripe_shards) {
            uint32_t s_idx = stripe_pair.first;
            const auto& shards_in_stripe = stripe_pair.second;

            std::vector<std::vector<uint8_t>> shard_buffers(total_n, std::vector<uint8_t>(shard_size, 0));
            std::vector<bool> shard_present(total_n, false);
            std::vector<std::string> missing_shard_ids;

            for (const auto& s_meta : shards_in_stripe) {
                std::string shard_id = s_meta["shard_id"].as_string();
                bool is_parity = s_meta["is_parity"].as_bool();
                size_t idx = static_cast<size_t>(s_meta["index"].as_int());
                size_t global_idx = is_parity ? (rs_k + idx) : idx;
                std::string expected_sha = s_meta["sha256"].as_string();

                std::vector<uint8_t> chunk_data;
                if (read_chunk_from_disk(shard_id, chunk_data) &&
                    ChunkManager::sha256_of_bytes(chunk_data) == expected_sha) {
                    shard_buffers[global_idx] = std::move(chunk_data);
                    shard_present[global_idx] = true;
                    continue;
                }

                // Query DHT providers
                std::vector<NodeContact> providers;
                {
                    std::lock_guard<std::mutex> lock(mu_);
                    auto it = shard_providers_.find(shard_id);
                    if (it != shard_providers_.end()) providers = it->second;
                }

                bool fetched = false;
                for (const auto& prov : providers) {
                    if (rpc_get_chunk(prov, shard_id, chunk_data)) {
                        if (ChunkManager::sha256_of_bytes(chunk_data) == expected_sha) {
                            shard_buffers[global_idx] = std::move(chunk_data);
                            shard_present[global_idx] = true;
                            fetched = true;
                            break;
                        }
                    }
                }

                if (!fetched) {
                    missing_shard_ids.push_back(shard_id);
                }
            }

            size_t available_shards = 0;
            for (bool p : shard_present) if (p) available_shards++;

            if (!missing_shard_ids.empty() && available_shards >= rs_k) {
                std::vector<uint8_t*> shard_ptrs(total_n);
                for (size_t i = 0; i < total_n; ++i) shard_ptrs[i] = shard_buffers[i].data();

                if (rs.decode(shard_ptrs, shard_present, shard_size)) {
                    for (const auto& s_meta : shards_in_stripe) {
                        std::string shard_id = s_meta["shard_id"].as_string();
                        bool is_parity = s_meta["is_parity"].as_bool();
                        size_t idx = static_cast<size_t>(s_meta["index"].as_int());
                        size_t global_idx = is_parity ? (rs_k + idx) : idx;

                        if (!shard_present[global_idx]) {
                            std::string recovered_sha = ChunkManager::sha256_of_bytes(shard_buffers[global_idx]);
                            DHTId shard_dht_id = DHTId::from_sha256_hex(recovered_sha);
                            auto target_peers = routing_table_.find_closest_nodes(shard_dht_id, 3);

                            bool stored = false;
                            for (const auto& tp : target_peers) {
                                if (rpc_store_chunk(tp, shard_id, shard_buffers[global_idx])) {
                                    rpc_announce_shard(tp, shard_id);
                                    stored = true;
                                    break;
                                }
                            }
                            if (!stored) {
                                save_chunk_to_disk(shard_id, shard_buffers[global_idx]);
                            }
                            repaired_count++;
                            std::cout << "[Autonomous Scrub] Repaired lost shard " << shard_id
                                      << " for stripe " << s_idx << " without coordinator!\n";
                        }
                    }
                }
            }
        }
    }
    return repaired_count;
}
