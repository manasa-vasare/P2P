#!/usr/bin/env bash
# ============================================================================
# build.sh - Build the Pure P2P node binary on Linux (Ubuntu/Debian)
# Run this on EVERY VM:  bash build.sh
# ============================================================================
set -e

REPO_DIR="$(cd "$(dirname "$0")/.." && pwd)"
cd "$REPO_DIR"

echo "============================================"
echo "  P2P Resilient Storage Engine - Linux Build"
echo "  Repo: $REPO_DIR"
echo "============================================"

# Install dependencies (only if missing)
if ! command -v g++ &>/dev/null; then
    echo "[*] Installing build tools..."
    sudo apt-get update -qq
    sudo apt-get install -y build-essential libssl-dev
else
    # Ensure libssl-dev is present
    if ! dpkg -s libssl-dev &>/dev/null 2>&1; then
        echo "[*] Installing libssl-dev..."
        sudo apt-get update -qq
        sudo apt-get install -y libssl-dev
    fi
fi

echo "[*] Building p2p_node..."

mkdir -p bin

g++ -std=c++17 -O2 -I. \
    engine/coding/gf256.cpp \
    engine/coding/reed_solomon.cpp \
    engine/coding/adaptive_chunker.cpp \
    engine/chunking/chunk_manager.cpp \
    engine/communication/protocol.cpp \
    engine/communication/tcp_client.cpp \
    engine/communication/tcp_server.cpp \
    engine/dht/dht_id.cpp \
    engine/dht/routing_table.cpp \
    engine/p2p/p2p_node.cpp \
    engine/web/p2p_http_server.cpp \
    p2p/main.cpp \
    -lpthread -lcrypto \
    -o bin/p2p_node

echo ""
echo "[SUCCESS] Built: $REPO_DIR/bin/p2p_node"
echo ""
echo "Usage:"
echo "  ./bin/p2p_node --port 7001 --storage data/node1 --announce-ip <THIS_VM_IP>"
echo "  ./bin/p2p_node --port 7001 --storage data/node1 --announce-ip <THIS_VM_IP> --bootstrap <OTHER_VM_IP>:7001"
