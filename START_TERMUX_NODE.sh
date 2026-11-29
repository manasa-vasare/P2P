#!/usr/bin/env bash
# ============================================================================
# START_TERMUX_NODE.sh - 1-Click Launch for Android Phone / Tablet (Termux)
# ============================================================================
cd "$(dirname "$0")"

# 1. Compile binary if missing
if [ ! -f "bin/p2p_node" ]; then
    echo "[*] Compiling p2p_node for Android..."
    bash deploy_linux/build.sh
fi

# 2. Automatically find phone's Wi-Fi IP address (Android wlan0)
PHONE_IP=$(ifconfig 2>/dev/null | grep -A 1 'wlan0' | grep 'inet ' | awk '{print $2}' | sed 's/addr://')
if [ -z "$PHONE_IP" ]; then
    PHONE_IP=$(ip -4 addr show wlan0 2>/dev/null | grep -oP '(?<=inet\s)\d+(\.\d+){3}' | head -n 1)
fi
if [ -z "$PHONE_IP" ]; then
    PHONE_IP=$(ifconfig 2>/dev/null | grep 'inet ' | grep -v '127.0.0.1' | awk '{print $2}' | sed 's/addr://' | head -n 1)
fi
if [ -z "$PHONE_IP" ]; then
    PHONE_IP="127.0.0.1"
fi

# 3. Laptop bootstrap host IP (defaults to 192.168.1.8)
BOOTSTRAP_HOST="${1:-192.168.1.8}"
BOOTSTRAP_PORT="${2:-7001}"

echo "=================================================="
echo "  P2P Resilient Engine - Mobile Swarm Node"
echo "  Detected Phone IP: $PHONE_IP"
echo "  Bootstrap Laptop:  $BOOTSTRAP_HOST:$BOOTSTRAP_PORT"
echo "  Mobile Web UI:     http://localhost:8084"
echo "=================================================="

# 4. Launch Decentralized Mobile Peer Node
./bin/p2p_node --daemon \
    --port 7004 \
    --storage data/node_mobile \
    --announce-ip "$PHONE_IP" \
    --bootstrap "$BOOTSTRAP_HOST:$BOOTSTRAP_PORT" \
    --web-port 8084
