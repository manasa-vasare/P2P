// ============================================================================
// p2p_http_server.hpp - Native HTTP/1.1 Web Dashboard & REST API Server
//
// Serves:
//   - GET  /                     Web Application Dashboard (HTML/CSS/JS)
//   - GET  /api/status           Cluster & Node health telemetry
//   - GET  /api/files            Published file manifests & shard distribution
//   - POST /api/publish          Upload file -> Chunk -> RS Encode -> Disperse to DHT
//   - GET  /api/download?hash=X  Download file from DHT mesh -> Reconstruct -> Stream
//   - POST /api/repair           On-demand autonomous durability scrubbing & repair
//   - POST /api/ping             Ping peer (ip, port) to add to DHT routing table
// ============================================================================
#pragma once

#include <atomic>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>

#include "../communication/socket_compat.hpp"

class P2PNode;

class P2PHttpServer {
public:
    P2PHttpServer(P2PNode& node, uint16_t port = 8080, std::string bind_ip = "0.0.0.0");
    ~P2PHttpServer();

    P2PHttpServer(const P2PHttpServer&) = delete;
    P2PHttpServer& operator=(const P2PHttpServer&) = delete;

    bool start();
    void stop();
    uint16_t port() const { return port_; }

private:
    P2PNode& node_;
    uint16_t port_;
    std::string bind_ip_;

    socket_t listen_fd_ = INVALID_SOCK;
    std::mutex listen_mu_;
    std::atomic<bool> running_{false};
    std::thread accept_thread_;

    void accept_loop();
    void handle_client(socket_t client_fd);
    void close_listener();
};
