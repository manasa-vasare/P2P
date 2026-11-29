#!/usr/bin/env bash
# ========================================================
# start_linux_node.sh - 1-Click Launch for Ubuntu / Kali
# ========================================================
cd "$(dirname "$0")"

echo "========================================================"
echo "  Launching Linux Peer Node (P2P Resilient Mesh)"
echo "========================================================"

# Auto-detect local LAN / VM IP
LOCAL_IP=$(hostname -I | awk '{print $1}')
if [ -z "$LOCAL_IP" ]; then
    LOCAL_IP="127.0.0.1"
fi

# Set default bootstrap host IP (can be passed as 1st argument)
BOOTSTRAP_IP="${1:-192.168.80.1}"
BOOTSTRAP_PORT="${2:-7001}"
NODE_PORT="${3:-7002}"
WEB_PORT="${4:-8082}"

# Compile if binary is missing
if [ ! -f "bin/p2p_node" ]; then
    echo "[*] Compiling binary first..."
    bash deploy_linux/build.sh
fi

echo "Node IP:    $LOCAL_IP"
echo "Port:       $NODE_PORT"
echo "Web UI:     http://localhost:$WEB_PORT"
echo "Bootstrap:  $BOOTSTRAP_IP:$BOOTSTRAP_PORT"
echo "========================================================"

# Open web dashboard in default Linux browser if xdg-open exists
if command -v xdg-open &>/dev/null; then
    xdg-open "http://localhost:$WEB_PORT" &>/dev/null &
fi

./bin/p2p_node --daemon \
    --port "$NODE_PORT" \
    --bind 0.0.0.0 \
    --announce-ip "$LOCAL_IP" \
    --bootstrap "$BOOTSTRAP_IP:$BOOTSTRAP_PORT" \
    --web-port "$WEB_PORT"
