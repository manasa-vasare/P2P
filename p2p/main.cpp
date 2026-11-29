// ============================================================================
// main.cpp - Entry point for Pure P2P Resilient File Storage & Recovery Node
// ============================================================================
#include <iostream>
#include <string>
#include <sstream>
#include <vector>
#include <csignal>
#include <thread>
#include <chrono>

#include "engine/p2p/p2p_node.hpp"
#include "engine/web/p2p_http_server.hpp"

static P2PNode* g_node = nullptr;
static P2PHttpServer* g_web_server = nullptr;

static void signal_handler(int sig) {
    (void)sig;
    std::cout << "\n[P2P Node] Shutting down gracefully...\n";
    if (g_web_server) {
        g_web_server->stop();
    }
    if (g_node) {
        g_node->stop();
    }
    std::exit(0);
}

static void print_help() {
    std::cout << "\n=== Pure P2P Resilient File Storage & Recovery Engine ===\n"
              << "Interactive Commands:\n"
              << "  publish <filepath>          - Chunk, encode (RS), distribute and publish file to DHT\n"
              << "  download <hash> <dest_path> - Fetch manifest, retrieve shards from peers, decode & verify\n"
              << "  peers                       - Display all known peers in the Kademlia routing table\n"
              << "  ping <ip> <port>            - Ping peer and add to routing table\n"
              << "  shards                      - Display locally stored shard IDs\n"
              << "  files                       - Display hashes of published / cached files\n"
              << "  repair                      - Run an on-demand autonomous scrubbing & repair pass\n"
              << "  help                        - Show this command reference\n"
              << "  exit / quit                 - Stop node and exit\n\n";
}

int main(int argc, char* argv[]) {
    std::signal(SIGINT, signal_handler);
    std::signal(SIGTERM, signal_handler);

    P2PConfig config;
    std::string bootstrap_addr;
    bool daemon_mode = false;
    uint16_t web_port = 8080;
    bool enable_web = true;
    std::string command;
    std::vector<std::string> cmd_args;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--port" && i + 1 < argc) {
            config.port = static_cast<uint16_t>(std::stoi(argv[++i]));
        } else if (arg == "--web-port" && i + 1 < argc) {
            web_port = static_cast<uint16_t>(std::stoi(argv[++i]));
            enable_web = true;
        } else if (arg == "--no-web") {
            enable_web = false;
        } else if (arg == "--id" && i + 1 < argc) {
            config.node_id_hex = argv[++i];
        } else if (arg == "--storage" && i + 1 < argc) {
            config.storage_dir = argv[++i];
        } else if (arg == "--bootstrap" && i + 1 < argc) {
            bootstrap_addr = argv[++i];
        } else if (arg == "--announce-ip" && i + 1 < argc) {
            config.announce_ip = argv[++i];
        } else if (arg == "--bind" && i + 1 < argc) {
            config.bind_ip = argv[++i];
        } else if (arg == "--daemon") {
            daemon_mode = true;
        } else if (command.empty() && (arg == "publish" || arg == "download" || arg == "daemon")) {
            command = arg;
        } else {
            cmd_args.push_back(arg);
        }
    }

    if (config.storage_dir == "data/node") {
        config.storage_dir = "data/node_" + std::to_string(config.port);
    }

    P2PNode node(config);
    g_node = &node;

    if (!node.start()) {
        std::cerr << "[P2P Node] Failed to bind/listen on port " << config.port << "\n";
        return 1;
    }

    std::unique_ptr<P2PHttpServer> web_server;
    if (enable_web && command != "publish" && command != "download") {
        web_server = std::make_unique<P2PHttpServer>(node, web_port, config.bind_ip);
        if (web_server->start()) {
            g_web_server = web_server.get();
        } else {
            std::cerr << "[P2P Web Server] Warning: Could not bind web dashboard on port " << web_port << "\n";
        }
    }

    std::cout << "==================================================================\n";
    std::cout << "  PURE P2P RESILIENT DISTRIBUTED STORAGE ENGINE (C++17)\n";
    std::cout << "  Node ID:   " << node.id().to_hex() << "\n";
    std::cout << "  Listening: " << config.announce_ip << ":" << config.port << "\n";
    if (g_web_server) {
        std::cout << "  Web App:   http://" << config.announce_ip << ":" << web_port << "\n";
    }
    std::cout << "  Storage:   " << config.storage_dir << "\n";
    std::cout << "==================================================================\n";

    if (!bootstrap_addr.empty()) {
        size_t colon = bootstrap_addr.find(':');
        if (colon != std::string::npos) {
            std::string b_ip = bootstrap_addr.substr(0, colon);
            uint16_t b_port = static_cast<uint16_t>(std::stoi(bootstrap_addr.substr(colon + 1)));
            std::cout << "[P2P] Bootstrapping from " << b_ip << ":" << b_port << "...\n";
            if (node.bootstrap(b_ip, b_port)) {
                std::cout << "[P2P] Bootstrapped successfully! Known peers: "
                          << node.known_peers_count() << "\n";
            } else {
                std::cerr << "[P2P] Warning: Bootstrap peer unreachable.\n";
            }
        }
    }

    if (command == "publish" && !cmd_args.empty()) {
        std::string hash = node.publish_file(cmd_args[0]);
        std::cout << "\n[PUBLISH OK] File SHA-256 Root Hash: " << hash << "\n";
        return 0;
    } else if (command == "download" && cmd_args.size() >= 2) {
        bool ok = node.download_file(cmd_args[0], cmd_args[1]);
        return ok ? 0 : 1;
    } else if (daemon_mode || command == "daemon") {
        std::cout << "[P2P Node] Running in daemon mode. Press Ctrl+C to stop.\n";
        while (true) {
            std::this_thread::sleep_for(std::chrono::seconds(1));
        }
        return 0;
    }

    // Interactive CLI Shell
    print_help();
    std::string line;
    std::cout << "p2p-node:" << config.port << "> ";
    while (std::getline(std::cin, line)) {
        if (line.empty()) {
            std::cout << "p2p-node:" << config.port << "> ";
            continue;
        }

        std::stringstream ss(line);
        std::string cmd;
        ss >> cmd;

        if (cmd == "exit" || cmd == "quit") {
            break;
        } else if (cmd == "help") {
            print_help();
        } else if (cmd == "peers") {
            auto peers = node.get_peers();
            std::cout << "\nKnown DHT Peers (" << peers.size() << "):\n";
            for (const auto& p : peers) {
                std::cout << "  - ID: " << p.id.to_hex().substr(0, 16) << "... "
                          << " Address: " << p.ip << ":" << p.port << "\n";
            }
            std::cout << "\n";
        } else if (cmd == "ping") {
            std::string ip;
            uint16_t port;
            if (ss >> ip >> port) {
                if (node.ping_peer(ip, port)) {
                    std::cout << "PING to " << ip << ":" << port << " OK (Pong received)\n";
                } else {
                    std::cout << "PING to " << ip << ":" << port << " FAILED\n";
                }
            } else {
                std::cout << "Usage: ping <ip> <port>\n";
            }
        } else if (cmd == "shards") {
            auto shards = node.get_local_shards();
            std::cout << "\nLocally Stored Shards (" << shards.size() << "):\n";
            for (const auto& s : shards) {
                std::cout << "  - " << s << "\n";
            }
            std::cout << "\n";
        } else if (cmd == "files") {
            auto hashes = node.get_published_hashes();
            std::cout << "\nLocally Known / Published Content Hashes (" << hashes.size() << "):\n";
            for (const auto& h : hashes) {
                std::cout << "  - " << h << "\n";
            }
            std::cout << "\n";
        } else if (cmd == "publish") {
            std::string fpath;
            if (ss >> fpath) {
                try {
                    std::string hash = node.publish_file(fpath);
                    std::cout << "\n[PUBLISH SUCCESS] Root SHA-256 Hash: " << hash << "\n\n";
                } catch (const std::exception& e) {
                    std::cerr << "Publish error: " << e.what() << "\n";
                }
            } else {
                std::cout << "Usage: publish <filepath>\n";
            }
        } else if (cmd == "download") {
            std::string hash, dest;
            if (ss >> hash >> dest) {
                if (!node.download_file(hash, dest)) {
                    std::cerr << "Download failed.\n";
                }
            } else {
                std::cout << "Usage: download <hash> <dest_path>\n";
            }
        } else if (cmd == "repair") {
            size_t count = node.perform_scrub_and_repair();
            std::cout << "Autonomous scrub completed. Repaired shards: " << count << "\n";
        } else {
            std::cout << "Unknown command: '" << cmd << "'. Type 'help' for commands.\n";
        }

        std::cout << "p2p-node:" << config.port << "> ";
    }

    node.stop();
    return 0;
}
