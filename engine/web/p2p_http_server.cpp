// ============================================================================
// p2p_http_server.cpp - Native HTTP/1.1 Web Dashboard & REST API Implementation
// ============================================================================
#include "p2p_http_server.hpp"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <vector>

#include "engine/p2p/p2p_node.hpp"
#include "engine/communication/protocol.hpp"

namespace fs = std::filesystem;

namespace {

std::string to_lower(std::string s) {
    for (char& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}

std::string trim(const std::string& s) {
    size_t a = 0;
    while (a < s.size() && (s[a] == ' ' || s[a] == '\t' || s[a] == '\r' || s[a] == '\n')) ++a;
    size_t b = s.size();
    while (b > a && (s[b - 1] == ' ' || s[b - 1] == '\t' || s[b - 1] == '\r' || s[b - 1] == '\n')) --b;
    return s.substr(a, b - a);
}

std::string url_decode(const std::string& s) {
    std::string out;
    out.reserve(s.size());
    for (size_t i = 0; i < s.size(); ++i) {
        if (s[i] == '%' && i + 2 < s.size()) {
            auto hex = [](char c) -> int {
                if (c >= '0' && c <= '9') return c - '0';
                if (c >= 'a' && c <= 'f') return c - 'a' + 10;
                if (c >= 'A' && c <= 'F') return c - 'A' + 10;
                return -1;
            };
            int hi = hex(s[i + 1]);
            int lo = hex(s[i + 2]);
            if (hi >= 0 && lo >= 0) {
                out.push_back(static_cast<char>((hi << 4) | lo));
                i += 2;
                continue;
            }
        } else if (s[i] == '+') {
            out.push_back(' ');
            continue;
        }
        out.push_back(s[i]);
    }
    return out;
}

std::string get_query_param(const std::string& query, const std::string& key) {
    size_t pos = 0;
    while (pos < query.size()) {
        size_t amp = query.find('&', pos);
        std::string pair = (amp == std::string::npos) ? query.substr(pos) : query.substr(pos, amp - pos);
        size_t eq = pair.find('=');
        if (eq != std::string::npos) {
            if (url_decode(pair.substr(0, eq)) == key) {
                return url_decode(pair.substr(eq + 1));
            }
        }
        if (amp == std::string::npos) break;
        pos = amp + 1;
    }
    return "";
}

void send_http_response(socket_t fd,
                        int status_code,
                        const std::string& status_text,
                        const std::string& content_type,
                        const std::string& body,
                        const std::string& extra_headers = "") {
    std::ostringstream hdr;
    hdr << "HTTP/1.1 " << status_code << " " << status_text << "\r\n"
        << "Content-Type: " << content_type << "\r\n"
        << "Content-Length: " << body.size() << "\r\n"
        << "Access-Control-Allow-Origin: *\r\n"
        << "Access-Control-Allow-Headers: Content-Type, Authorization, X-Filename\r\n"
        << "Access-Control-Allow-Methods: GET, POST, OPTIONS\r\n"
        << "Connection: close\r\n"
        << extra_headers
        << "\r\n";
    const std::string h = hdr.str();
    proto::send_all(fd, h.data(), h.size());
    if (!body.empty()) proto::send_all(fd, body.data(), body.size());
}

void send_json(socket_t fd, int status_code, const std::string& status_text, const json::Json& j) {
    send_http_response(fd, status_code, status_text, "application/json; charset=utf-8", j.dump(2));
}

bool parse_multipart_file(const std::string& content_type,
                          const std::vector<uint8_t>& body,
                          std::string& filename_out,
                          std::vector<uint8_t>& file_bytes_out) {
    std::string ct_low = to_lower(content_type);
    size_t bpos = ct_low.find("boundary=");
    if (bpos == std::string::npos) return false;
    std::string boundary = content_type.substr(bpos + 9);
    size_t semi = boundary.find(';');
    if (semi != std::string::npos) boundary = boundary.substr(0, semi);
    boundary = trim(boundary);
    if (boundary.size() >= 2 && boundary.front() == '"' && boundary.back() == '"') {
        boundary = boundary.substr(1, boundary.size() - 2);
    }
    if (boundary.empty()) return false;

    const std::string delim = "--" + boundary;
    const std::string raw(reinterpret_cast<const char*>(body.data()), body.size());

    size_t pos = raw.find(delim);
    while (pos != std::string::npos) {
        size_t part_start = pos + delim.size();
        if (part_start + 2 <= raw.size() && raw.substr(part_start, 2) == "--") break;
        if (part_start + 2 <= raw.size() && raw.substr(part_start, 2) == "\r\n") part_start += 2;

        size_t hdr_end = raw.find("\r\n\r\n", part_start);
        if (hdr_end == std::string::npos) break;

        std::string part_hdr = raw.substr(part_start, hdr_end - part_start);
        size_t data_start = hdr_end + 4;
        size_t next_delim = raw.find("\r\n" + delim, data_start);
        if (next_delim == std::string::npos) break;

        size_t fn_pos = part_hdr.find("filename=\"");
        if (fn_pos != std::string::npos) {
            fn_pos += 10;
            size_t fn_end = part_hdr.find('"', fn_pos);
            if (fn_end != std::string::npos) {
                filename_out = fs::path(part_hdr.substr(fn_pos, fn_end - fn_pos)).filename().string();
            }
            file_bytes_out.assign(body.begin() + static_cast<std::ptrdiff_t>(data_start),
                                  body.begin() + static_cast<std::ptrdiff_t>(next_delim));
            return true;
        }
        pos = next_delim + 2;
    }
    return false;
}

std::string load_dashboard_html() {
    std::vector<std::string> search_paths = {
        "web/index.html",
        "../web/index.html",
        "../../web/index.html",
        "/home/vanyx/P2P-Resilient-File-Storage-Engine/web/index.html"
    };

    for (const auto& sp : search_paths) {
        if (fs::exists(sp)) {
            std::ifstream ifs(sp, std::ios::binary);
            if (ifs) {
                std::stringstream buffer;
                buffer << ifs.rdbuf();
                return buffer.str();
            }
        }
    }

    // Embedded fallback
    return R"HTML(<!DOCTYPE html>
<html>
<head><title>OrbitP2P Cluster</title></head>
<body style="font-family:sans-serif; background:#0b0f19; color:#f8fafc; padding:40px;">
  <h2>OrbitP2P Resilient File Storage Node</h2>
  <p>Status: ONLINE</p>
  <p>Place web/index.html in the repository directory to view the full graphical dashboard.</p>
</body>
</html>)HTML";
}

} // namespace

P2PHttpServer::P2PHttpServer(P2PNode& node, uint16_t port, std::string bind_ip)
    : node_(node), port_(port), bind_ip_(std::move(bind_ip)) {}

P2PHttpServer::~P2PHttpServer() {
    stop();
}

bool P2PHttpServer::start() {
    if (running_.load()) return true;
    sock_init();

    listen_fd_ = ::socket(AF_INET, SOCK_STREAM, 0);
    if (listen_fd_ == INVALID_SOCK) return false;

    int opt = 1;
#ifdef _WIN32
    ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, reinterpret_cast<const char*>(&opt), sizeof(opt));
#else
    ::setsockopt(listen_fd_, SOL_SOCKET, SO_REUSEADDR, &opt, sizeof(opt));
#endif

    sockaddr_in addr{};
    addr.sin_family = AF_INET;
    addr.sin_port = htons(port_);
    if (bind_ip_ == "0.0.0.0" || bind_ip_.empty()) {
        addr.sin_addr.s_addr = htonl(INADDR_ANY);
    } else {
        inet_pton(AF_INET, bind_ip_.c_str(), &addr.sin_addr);
    }

    if (::bind(listen_fd_, reinterpret_cast<sockaddr*>(&addr), sizeof(addr)) != 0) {
        std::cerr << "[P2P Web Server] Failed to bind to " << bind_ip_ << ":" << port_ << "\n";
        close_listener();
        return false;
    }

    if (::listen(listen_fd_, 64) != 0) {
        std::cerr << "[P2P Web Server] Failed to listen on " << bind_ip_ << ":" << port_ << "\n";
        close_listener();
        return false;
    }

    running_.store(true);
    accept_thread_ = std::thread(&P2PHttpServer::accept_loop, this);
    return true;
}

void P2PHttpServer::close_listener() {
    std::lock_guard<std::mutex> lk(listen_mu_);
    if (listen_fd_ != INVALID_SOCK) {
        sock_close(listen_fd_);
        listen_fd_ = INVALID_SOCK;
    }
}

void P2PHttpServer::stop() {
    if (!running_.exchange(false)) return;
    close_listener();
    if (accept_thread_.joinable()) {
        accept_thread_.join();
    }
}

void P2PHttpServer::accept_loop() {
    while (running_.load()) {
        sockaddr_in client_addr{};
        socklen_t client_len = sizeof(client_addr);
        socket_t cfd = ::accept(listen_fd_, reinterpret_cast<sockaddr*>(&client_addr), &client_len);
        if (cfd == INVALID_SOCK) {
            if (!running_.load()) break;
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
            continue;
        }

        std::thread([this, cfd]() {
            handle_client(cfd);
        }).detach();
    }
}

void P2PHttpServer::handle_client(socket_t client_fd) {
    proto::tune_socket(client_fd);
    proto::set_timeouts(client_fd, 8000, 8000);

    std::vector<char> raw_header_buf;
    raw_header_buf.reserve(8192);
    char ch;
    bool found_hdr = false;

    while (raw_header_buf.size() < 65536) {
        int r = ::recv(client_fd, &ch, 1, 0);
        if (r <= 0) break;
        raw_header_buf.push_back(ch);
        if (raw_header_buf.size() >= 4) {
            size_t n = raw_header_buf.size();
            if (raw_header_buf[n - 4] == '\r' && raw_header_buf[n - 3] == '\n' &&
                raw_header_buf[n - 2] == '\r' && raw_header_buf[n - 1] == '\n') {
                found_hdr = true;
                break;
            }
        }
    }

    if (!found_hdr) {
        sock_close(client_fd);
        return;
    }

    std::string header_str(raw_header_buf.data(), raw_header_buf.size());
    std::istringstream iss(header_str);
    std::string req_line;
    std::getline(iss, req_line);
    req_line = trim(req_line);

    std::string method, full_path, version;
    {
        std::istringstream rls(req_line);
        rls >> method >> full_path >> version;
    }

    std::string path = full_path;
    std::string query;
    size_t qpos = full_path.find('?');
    if (qpos != std::string::npos) {
        path = full_path.substr(0, qpos);
        query = full_path.substr(qpos + 1);
    }

    std::map<std::string, std::string> headers;
    std::string hline;
    while (std::getline(iss, hline)) {
        hline = trim(hline);
        if (hline.empty()) break;
        size_t c = hline.find(':');
        if (c != std::string::npos) {
            std::string k = to_lower(trim(hline.substr(0, c)));
            std::string v = trim(hline.substr(c + 1));
            headers[k] = v;
        }
    }

    // Read Body if Content-Length specified
    size_t content_len = 0;
    if (headers.find("content-length") != headers.end()) {
        try { content_len = std::stoull(headers["content-length"]); } catch (...) {}
    }

    std::vector<uint8_t> body;
    if (content_len > 0) {
        // Limit to 64 MB
        if (content_len > 64 * 1024 * 1024) {
            send_http_response(client_fd, 413, "Payload Too Large", "text/plain", "File size exceeds 64MB limit.");
            sock_close(client_fd);
            return;
        }
        body.resize(content_len);
        if (proto::recv_all(client_fd, body.data(), content_len) != proto::RecvStatus::OK) {
            sock_close(client_fd);
            return;
        }
    }

    // OPTIONS / CORS Preflight
    if (method == "OPTIONS") {
        send_http_response(client_fd, 204, "No Content", "text/plain", "");
        sock_close(client_fd);
        return;
    }

    // Route: GET / or GET /index.html
    if (method == "GET" && (path == "/" || path == "/index.html")) {
        std::string html = load_dashboard_html();
        send_http_response(client_fd, 200, "OK", "text/html; charset=utf-8", html);
        sock_close(client_fd);
        return;
    }

    // Route: GET /api/status
    if (method == "GET" && path == "/api/status") {
        json::Json res = json::Json::object();
        res["status"] = "OK";
        res["node_id"] = node_.id().to_hex();
        res["announce_ip"] = node_.config().announce_ip;
        res["port"] = static_cast<long long>(node_.port());
        res["web_port"] = static_cast<long long>(port_);
        res["storage_dir"] = node_.config().storage_dir;

        auto peers = node_.get_peers();
        json::Json p_arr = json::Json::array();
        size_t online_peers_count = 0;
        std::set<std::string> seen_endpoints;
        std::string self_ann_ip = node_.config().announce_ip;
        uint16_t self_port = node_.port();

        for (const auto& p : peers) {
            // Skip self: match node ID or matching endpoint (IP and port)
            if (p.id == node_.id()) {
                continue;
            }
            if ((p.ip == self_ann_ip && p.port == self_port) ||
                (p.port == self_port && (p.ip == "127.0.0.1" || p.ip == "localhost" || p.ip == "0.0.0.0"))) {
                continue;
            }
            // Skip host-only VM adapters (VMware/VirtualBox) if running on physical LAN
            bool is_vm = (p.ip.rfind("192.168.80.", 0) == 0 || p.ip.rfind("192.168.110.", 0) == 0 || p.ip.rfind("192.168.56.", 0) == 0);
            bool self_is_vm = (self_ann_ip.rfind("192.168.80.", 0) == 0 || self_ann_ip.rfind("192.168.110.", 0) == 0);
            if (is_vm && !self_is_vm) {
                continue;
            }

            std::string ep = p.ip + ":" + std::to_string(p.port);
            if (seen_endpoints.count(ep)) continue;
            seen_endpoints.insert(ep);

            json::Json pj = json::Json::object();
            pj["id"] = p.id.to_hex();
            pj["ip"] = p.ip;
            pj["port"] = static_cast<long long>(p.port);

            // Multi-OS LAN probe: 800ms connect timeout to account for VM virtual network translation
            TCPClient probe(800, 1000);
            bool alive = probe.connect_to(p.ip, p.port);
            pj["online"] = alive;
            if (alive) online_peers_count++;
            p_arr.push_back(pj);
        }
        res["peers"] = p_arr;
        res["peers_count"] = static_cast<long long>(p_arr.size());
        res["online_count"] = static_cast<long long>(online_peers_count + 1); // +1 for self
        res["total_nodes"] = static_cast<long long>(p_arr.size() + 1);

        auto shards = node_.get_local_shards();
        json::Json s_arr = json::Json::array();
        for (const auto& s : shards) s_arr.push_back(s);
        res["local_shards"] = s_arr;
        res["local_shards_count"] = static_cast<long long>(shards.size());

        auto pub_hashes = node_.get_published_hashes();
        json::Json h_arr = json::Json::array();
        for (const auto& h : pub_hashes) h_arr.push_back(h);
        res["published_files"] = h_arr;
        res["published_count"] = static_cast<long long>(pub_hashes.size());

        send_json(client_fd, 200, "OK", res);
        sock_close(client_fd);
        return;
    }

    // Route: GET /api/files
    if (method == "GET" && path == "/api/files") {
        auto manifests = node_.get_all_manifests();
        json::Json arr = json::Json::array();
        for (const auto& pair : manifests) {
            arr.push_back(pair.second);
        }
        send_json(client_fd, 200, "OK", arr);
        sock_close(client_fd);
        return;
    }

    // Route: POST /api/publish
    if (method == "POST" && path == "/api/publish") {
        std::string filename = "uploaded_file.bin";
        std::vector<uint8_t> file_bytes;

        std::string ct = headers["content-type"];
        if (ct.find("multipart/form-data") != std::string::npos) {
            if (!parse_multipart_file(ct, body, filename, file_bytes)) {
                json::Json err = json::Json::object();
                err["error"] = "Invalid multipart payload";
                send_json(client_fd, 400, "Bad Request", err);
                sock_close(client_fd);
                return;
            }
        } else {
            // Raw binary upload
            if (headers.find("x-filename") != headers.end()) {
                filename = headers["x-filename"];
            }
            file_bytes = std::move(body);
        }

        if (file_bytes.empty()) {
            json::Json err = json::Json::object();
            err["error"] = "Empty file payload";
            send_json(client_fd, 400, "Bad Request", err);
            sock_close(client_fd);
            return;
        }

        // Save to temporary file in storage directory
        fs::path tmp_path = fs::path(node_.config().storage_dir) / ("tmp_pub_" + std::to_string(std::chrono::system_clock::now().time_since_epoch().count()) + "_" + filename);
        fs::create_directories(tmp_path.parent_path());
        std::ofstream ofs(tmp_path, std::ios::binary);
        if (!ofs) {
            json::Json err = json::Json::object();
            err["error"] = "Failed to write temp staging file";
            send_json(client_fd, 500, "Internal Server Error", err);
            sock_close(client_fd);
            return;
        }
        ofs.write(reinterpret_cast<const char*>(file_bytes.data()), file_bytes.size());
        ofs.close();

        // Publish to P2P mesh
        std::string hash = node_.publish_file(tmp_path.string());
        std::error_code ec;
        fs::remove(tmp_path, ec);

        if (hash.empty()) {
            json::Json err = json::Json::object();
            err["error"] = "Publish operation failed in P2P mesh";
            send_json(client_fd, 500, "Internal Server Error", err);
            sock_close(client_fd);
            return;
        }

        json::Json resp = json::Json::object();
        resp["status"] = "OK";
        resp["file_sha256"] = hash;
        resp["file_name"] = filename;
        resp["file_size"] = static_cast<long long>(file_bytes.size());

        json::Json manifest;
        if (node_.get_manifest(hash, manifest)) {
            resp["manifest"] = manifest;
        }

        send_json(client_fd, 200, "OK", resp);
        sock_close(client_fd);
        return;
    }

    // Route: GET /api/download?hash=<hash>
    if (method == "GET" && path == "/api/download") {
        std::string hash = get_query_param(query, "hash");
        if (hash.empty()) {
            json::Json err = json::Json::object();
            err["error"] = "Missing 'hash' query parameter";
            send_json(client_fd, 400, "Bad Request", err);
            sock_close(client_fd);
            return;
        }

        std::string filename = "download_" + hash.substr(0, 8) + ".bin";
        json::Json manifest;
        if (node_.get_manifest(hash, manifest) && manifest.contains("file_name")) {
            filename = manifest["file_name"].as_string();
        }

        // Clean any temp prefix and ensure clean downloaded filename format
        if (filename.rfind("tmp_pub_", 0) == 0) {
            size_t sec_underscore = filename.find('_', 8);
            if (sec_underscore != std::string::npos && sec_underscore + 1 < filename.size()) {
                filename = filename.substr(sec_underscore + 1);
            }
        }
        std::string download_display_name = "recovered_" + filename;

        fs::path tmp_dl = fs::path(node_.config().storage_dir) / ("tmp_dl_" + hash + "_" + filename);
        fs::create_directories(tmp_dl.parent_path());

        bool ok = node_.download_file(hash, tmp_dl.string());
        if (!ok || !fs::exists(tmp_dl)) {
            json::Json err = json::Json::object();
            err["error"] = "Failed to download and reconstruct file from P2P mesh";
            send_json(client_fd, 502, "Bad Gateway", err);
            sock_close(client_fd);
            return;
        }

        std::ifstream ifs(tmp_dl, std::ios::binary);
        std::vector<char> data((std::istreambuf_iterator<char>(ifs)), std::istreambuf_iterator<char>());
        ifs.close();
        std::error_code ec;
        fs::remove(tmp_dl, ec);

        std::string extra_hdr = "Content-Disposition: attachment; filename=\"" + download_display_name + "\"\r\n"
                              + "X-Root-SHA256: " + hash + "\r\n";
        send_http_response(client_fd, 200, "OK", "application/octet-stream",
                           std::string(data.data(), data.size()), extra_hdr);
        sock_close(client_fd);
        return;
    }

    // Route: POST /api/repair
    if (method == "POST" && path == "/api/repair") {
        size_t count = node_.perform_scrub_and_repair();
        json::Json res = json::Json::object();
        res["status"] = "OK";
        res["repaired_shards"] = static_cast<long long>(count);
        send_json(client_fd, 200, "OK", res);
        sock_close(client_fd);
        return;
    }

    // Route: POST /api/ping?ip=X&port=Y
    if (method == "POST" && path == "/api/ping") {
        std::string ip = get_query_param(query, "ip");
        std::string port_str = get_query_param(query, "port");
        uint16_t port = 7001;
        if (!port_str.empty()) {
            try { port = static_cast<uint16_t>(std::stoi(port_str)); } catch (...) {}
        }

        bool ping_ok = false;
        if (!ip.empty()) {
            ping_ok = node_.ping_peer(ip, port);
        }

        json::Json res = json::Json::object();
        res["status"] = ping_ok ? "OK" : "FAILED";
        res["ip"] = ip;
        res["port"] = static_cast<long long>(port);
        res["known_peers"] = static_cast<long long>(node_.known_peers_count());
        send_json(client_fd, 200, "OK", res);
        sock_close(client_fd);
        return;
    }

    // 404 Not Found
    json::Json nf = json::Json::object();
    nf["error"] = "Not found: " + path;
    send_json(client_fd, 404, "Not Found", nf);
    sock_close(client_fd);
}
