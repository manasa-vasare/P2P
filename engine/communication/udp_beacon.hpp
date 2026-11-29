// ============================================================================
// udp_beacon.hpp - Zero-Configuration LAN Peer Auto-Discovery (E2 Extension)
// Broadcasts discovery beacons and listens for neighboring peers on UDP:7099
// ============================================================================
#pragma once

#include <atomic>
#include <chrono>
#include <functional>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "socket_compat.hpp"
#include "../../third_party/mini_json.hpp"

class UDPBeacon {
public:
    using PeerDiscoveredCallback = std::function<void(const std::string& ip, uint16_t port, const std::string& node_id)>;

    UDPBeacon(uint16_t broadcast_port,
              uint16_t self_tcp_port,
              std::string self_node_id,
              PeerDiscoveredCallback on_peer_found)
        : broadcast_port_(broadcast_port),
          self_tcp_port_(self_tcp_port),
          self_node_id_(std::move(self_node_id)),
          on_peer_found_(std::move(on_peer_found)) {}

    ~UDPBeacon() {
        stop();
    }

    bool start() {
        if (running_) return true;
        sock_init();
        running_ = true;

        listen_thread_ = std::thread(&UDPBeacon::listen_loop, this);
        broadcast_thread_ = std::thread(&UDPBeacon::broadcast_loop, this);
        return true;
    }

    void stop() {
        if (!running_) return;
        running_ = false;
        if (listen_sock_ != INVALID_SOCK) {
            sock_close(listen_sock_);
            listen_sock_ = INVALID_SOCK;
        }
        if (listen_thread_.joinable()) listen_thread_.join();
        if (broadcast_thread_.joinable()) broadcast_thread_.join();
    }

private:
    uint16_t broadcast_port_;
    uint16_t self_tcp_port_;
    std::string self_node_id_;
    PeerDiscoveredCallback on_peer_found_;

    std::atomic<bool> running_{false};
    socket_t listen_sock_ = INVALID_SOCK;
    std::thread listen_thread_;
    std::thread broadcast_thread_;

    void broadcast_loop() {
        socket_t bcast_sock = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (bcast_sock == INVALID_SOCK) return;

        int broadcast_enable = 1;
        ::setsockopt(bcast_sock, SOL_SOCKET, SO_BROADCAST,
                     reinterpret_cast<const char*>(&broadcast_enable), sizeof(broadcast_enable));

        sockaddr_in bcast_addr{};
        bcast_addr.sin_family = AF_INET;
        bcast_addr.sin_port = htons(broadcast_port_);
        bcast_addr.sin_addr.s_addr = htonl(INADDR_BROADCAST); // 255.255.255.255

        // Prepare message: ORBIT_P2P_BEACON <port> <node_id>
        std::string beacon_payload = "ORBIT_BEACON:" + std::to_string(self_tcp_port_) + ":" + self_node_id_;

        while (running_) {
            ::sendto(bcast_sock, beacon_payload.c_str(), static_cast<int>(beacon_payload.size()), 0,
                     reinterpret_cast<sockaddr*>(&bcast_addr), sizeof(bcast_addr));
            // Broadcast every 2 seconds
            for (int i = 0; i < 20 && running_; ++i) {
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            }
        }
        sock_close(bcast_sock);
    }

    void listen_loop() {
        listen_sock_ = ::socket(AF_INET, SOCK_DGRAM, 0);
        if (listen_sock_ == INVALID_SOCK) return;

        int reuse = 1;
#ifdef SO_REUSEADDR
        ::setsockopt(listen_sock_, SOL_SOCKET, SO_REUSEADDR,
                     reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#endif
#ifdef SO_REUSEPORT
        ::setsockopt(listen_sock_, SOL_SOCKET, SO_REUSEPORT,
                     reinterpret_cast<const char*>(&reuse), sizeof(reuse));
#endif

        sockaddr_in bind_addr{};
        bind_addr.sin_family = AF_INET;
        bind_addr.sin_port = htons(broadcast_port_);
        bind_addr.sin_addr.s_addr = htonl(INADDR_ANY);

        if (::bind(listen_sock_, reinterpret_cast<sockaddr*>(&bind_addr), sizeof(bind_addr)) != 0) {
            sock_close(listen_sock_);
            listen_sock_ = INVALID_SOCK;
            return;
        }

        char buf[512];
        while (running_) {
            sockaddr_in sender_addr{};
            socklen_t sender_len = sizeof(sender_addr);
            int n = ::recvfrom(listen_sock_, buf, sizeof(buf) - 1, 0,
                               reinterpret_cast<sockaddr*>(&sender_addr), &sender_len);
            if (n <= 0) break;
            buf[n] = '\0';
            std::string msg(buf);

            // Parse ORBIT_BEACON:<tcp_port>:<node_id>
            if (msg.rfind("ORBIT_BEACON:", 0) == 0) {
                std::string rest = msg.substr(13);
                size_t delim = rest.find(':');
                if (delim != std::string::npos) {
                    uint16_t peer_port = static_cast<uint16_t>(std::stoi(rest.substr(0, delim)));
                    std::string peer_id = rest.substr(delim + 1);

                    char sender_ip[INET_ADDRSTRLEN];
                    ::inet_ntop(AF_INET, &sender_addr.sin_addr, sender_ip, sizeof(sender_ip));

                    // Avoid connecting to self
                    if (peer_id != self_node_id_ && on_peer_found_) {
                        on_peer_found_(std::string(sender_ip), peer_port, peer_id);
                    }
                }
            }
        }
    }
};
