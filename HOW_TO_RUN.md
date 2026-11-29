# 🚀 Comprehensive Execution Guide: Pure P2P Resilient File Storage Engine
**Decentralized C++17 Distributed Storage Swarm with Cauchy Reed-Solomon RS(3,2) Erasure Coding & Kademlia DHT**

---

## 📌 Table of Contents
1. [Architecture & System Overview](#1-architecture--system-overview)
2. [Prerequisites & Environment Setup](#2-prerequisites--environment-setup)
3. [Scenario A: 1 Windows Host + 3 Linux VMs + 4th VM Requesting File (Recommended Demo)](#3-scenario-a-1-windows-host--3-linux-vms--4th-vm-requesting-file)
4. [Scenario B: 4 Physical Laptops on Same Wi-Fi / Hotspot](#4-scenario-b-4-physical-laptops-on-same-wi-fi--hotspot)
5. [Scenario C: Single-Machine Localhost Simulation (Automated Test)](#5-scenario-c-single-machine-localhost-simulation)
6. [Interactive Web Dashboard Guide](#6-interactive-web-dashboard-guide)
7. [CLI Command Reference](#7-cli-command-reference)
8. [Troubleshooting & FAQ](#8-troubleshooting--faq)

---

## 1. Architecture & System Overview

Unlike traditional centralized client-server storage (like Google Drive, S3, or HDFS NameNodes), this system is a **pure peer-to-peer storage engine**:
* **No Central Master:** Every node runs the exact same C++17 binary (`p2p_node`).
* **Content-Addressed Storage (CAS):** Files are cryptographically addressed by OpenSSL SHA-256 root hashes.
* **Smart-DACA Chunking:** Files are dynamically sliced into optimal chunk sizes based on file size and Shannon entropy.
* **Cauchy Reed-Solomon RS(3,2) Coding:** Each data stripe is split into $K=2$ Data Shards (`D0`, `D1`) and $M=1$ Cauchy Parity Shard (`P0`). Any 2 out of the 3 shards mathematically reconstruct the full file.
* **Kademlia DHT Routing:** Shard locations and manifests are tracked using a 256-bit XOR metric routing table with gossip healing.
* **Zero-Config Web UI:** Every node runs an embedded HTTP server rendering a dark glassmorphic dashboard with live peer cards, real-time shard matrix, and file transfers.

---

## 2. Prerequisites & Environment Setup

### A. Windows 11 Host
* **Pre-compiled Binary:** `bin\p2p_node.exe` is already compiled.
* **Dependencies:** `libcrypto-3-x64.dll` must be in `bin/` (the launch scripts copy this automatically).
* **Firewall Permission (Run Once):**
  Open PowerShell as Administrator and run:
  ```powershell
  cd C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Engine
  .\ALLOW_FIREWALL.bat
  ```
  *(Or execute: `New-NetFirewallRule -DisplayName "P2P Storage" -LocalPort 7001-7005,8081-8085 -Protocol TCP -Action Allow`)*

### B. Linux VMs (Ubuntu / Kali / Debian)
* **Packages Required:**
  ```bash
  sudo apt-get update && sudo apt-get install -y build-essential cmake libssl-dev xdg-utils
  ```
* **Network Mode in VMware:**
  Ensure VMs are set to **NAT** (`VMnet8` default subnet: `192.168.80.0/24`) or **Bridged** so they can ping the Windows host.

---

## 3. Scenario A: 1 Windows Host + 3 Linux VMs + 4th VM Requesting File

This is the ultimate live presentation scenario demonstrating **multi-node dispersal**, **late-joining node discovery**, and **fault-tolerant bit-perfect reconstruction**.

### Cluster Topology (VMware NAT Example)
| Node | Machine / OS | P2P Port | Web Port | IP Address | Role |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **Node 1** | Windows 11 Host | `7001` | `8081` | `192.168.80.1` | Initial Bootstrap & Uploader |
| **Node 2** | Ubuntu Linux VM | `7002` | `8082` | `192.168.80.133` | Storage Peer (Holds Shard D1) |
| **Node 3** | Kali Linux VM | `7003` | `8083` | `192.168.80.134` | Storage Peer (Holds Parity P0) |
| **Node 4** | 4th Linux VM / Late Peer | `7004` | `8084` | `192.168.80.135` | **Late-joining Requester (0 bytes)** |

---

### Step 1: Clean Previous State (On Windows Host)
In the project directory, run:
```powershell
.\PREPARE_DEMO.bat
```
*This clears previous test caches and temp shards so your cluster starts with a clean 0-file slate.*

---

### Step 2: Start Node 1 (Windows Host - Bootstrap)
Open PowerShell or double-click `START_WINDOWS_NODE.bat`:
```powershell
.\bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip 192.168.80.1 --web-port 8081
```
* The browser automatically opens to `http://localhost:8081`.
* It is listening for incoming peers on port `7001`.

---

### Step 3: Start Node 2 (Ubuntu Linux VM)
In the Ubuntu terminal:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7002 --bind 0.0.0.0 --announce-ip 192.168.80.133 --bootstrap 192.168.80.1:7001 --web-port 8082
```
* Ubuntu connects to Node 1, exchanges routing tables, and starts its dashboard at `http://localhost:8082`.
* Both Windows and Ubuntu dashboards now show **`2 / 2 Nodes Online`**.

---

### Step 4: Start Node 3 (Kali Linux VM)
In the Kali terminal:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7003 --bind 0.0.0.0 --announce-ip 192.168.80.134 --bootstrap 192.168.80.1:7001 --web-port 8083
```
* Kali connects to Node 1, discovers Node 2 through gossip, and opens its dashboard at `http://localhost:8083`.
* All dashboards now show **`3 / 3 Nodes Online`** with green status indicators.

---

### Step 5: Distribute File Across the Cluster (From Windows)
1. Open the Windows dashboard at **`http://localhost:8081`**.
2. Drag and drop any file (e.g. `test_sample.txt` or a PDF) into the **Upload Zone**.
3. Watch the live terminal & dashboard events:
   * **SHA-256 Hashing:** Root CID calculated.
   * **Cauchy RS Encoding:** Data sliced into $K=2$ data shards (`D0`, `D1`) and $M=1$ Cauchy parity shard (`P0`).
   * **Dispersal:** 
     - Shard `D0` stays on Windows (Node 1).
     - Shard `D1` is transmitted over TCP to Ubuntu (Node 2).
     - Shard `P0` is transmitted over TCP to Kali (Node 3).
4. Click **Inspect** on the Windows dashboard:
   You will see the **Shard Matrix** showing each shard mapped to its respective remote IP.
5. In Ubuntu and Kali terminals, verify the physical storage:
   ```bash
   # On Ubuntu:
   ls -la data/node_7002/shards/
   # On Kali:
   ls -la data/node_7003/shards/
   ```

---

### Step 6: 4th VM Comes in Late and Requests the File!
Now, boot up **VM 4** (which has never seen the file and holds 0 shards).

1. In VM 4 terminal, launch the node pointing to any existing active peer:
   ```bash
   ./bin/p2p_node --daemon --port 7004 --bind 0.0.0.0 --announce-ip 192.168.80.135 --bootstrap 192.168.80.1:7001 --web-port 8084
   ```
2. Open VM 4's web dashboard at **`http://localhost:8084`**:
   * It immediately syncs the cluster topology: **`4 / 4 Nodes Online`**.
   * In the **Distributed Content Drive** table, the file uploaded in Step 5 appears automatically via DHT metadata gossip!
3. **Download on VM 4:**
   * Click **Download** on VM 4's dashboard (or run the CLI command):
     ```bash
     ./bin/p2p_node download <ROOT_SHA256_HASH> downloaded_file.txt --bootstrap 192.168.80.1:7001
     ```
   * VM 4 queries DHT, contacts Node 1, Node 2, and Node 3 over TCP, pulls the shards, reassembles the file, verifies the SHA-256 checksum, and saves the identical file!

---

### Step 7: The "Kill Test" (Simulating Node Crash During 4th VM Download)
To prove resilience to evaluators:
1. **Kill Node 2 (Ubuntu):** Press `Ctrl + C` in Ubuntu's terminal.
2. Dashboards update to show degraded redundancy (**`3 / 4 Nodes Online`**).
3. On **VM 4**, click **Download** again:
   * VM 4 attempts to fetch Shard `D1` from Ubuntu &rarr; reports `UNAVAILABLE (Peer Offline)`.
   * VM 4 fetches surviving Shard `D0` from Windows and Parity Shard `P0` from Kali.
   * **Cauchy Reed-Solomon In-Memory Decoder** triggers in RAM:
     $$D_1 = c_1^{-1} \cdot (P_0 \oplus c_0 \cdot D_0) \pmod{GF(2^8)}$$
   * **Result:** **`[100% BIT-PERFECT MATCH CONFIRMED]`**! The file downloads completely intact despite the dead storage node!

---

## 4. Scenario B: 4 Physical Laptops on Same Wi-Fi / Hotspot

If presenting with 4 physical laptops connected to a common Wi-Fi router or phone hotspot:

1. **Connect all 4 laptops to the same Wi-Fi network.**
2. **Laptop 1 (First Node):**
   * Double-click `START_NODE.bat`.
   * It detects its Wi-Fi IP (e.g. `192.168.1.101`) and broadcasts UDP discovery beacons on port `7099`.
3. **Laptop 2, 3, and 4:**
   * Double-click `START_NODE.bat` on each laptop.
   * Built-in zero-config discovery finds Laptop 1 automatically without typing any IP address.
4. Open `http://localhost:8081` on each laptop to view the cluster.

---

## 5. Scenario C: Single-Machine Localhost Simulation

If you want to run a complete automated test on a single Windows laptop without running VMs:

1. Open PowerShell in the project directory:
   ```powershell
   .\test_pure_p2p.ps1
   ```
2. **What this automated script executes:**
   * Spawns Node 1 on `127.0.0.1:7001`.
   * Spawns Node 2 on `127.0.0.1:7002` (bootstrapped to 7001).
   * Spawns Node 3 on `127.0.0.1:7003` (bootstrapped to 7001).
   * Publishes a 150 KB test payload via Node 1 with Cauchy RS(3,2).
   * **Kills Node 2 process** to simulate sudden node failure.
   * Downloads and reconstructs the file on Node 3.
   * Performs byte-by-byte SHA-256 verification and prints **`ALL TESTS PASSED`**.

---

## 6. Interactive Web Dashboard Guide

Every node hosts its own dashboard on its designated web port (`8081`, `8082`, etc.):

| Section | Description |
| :--- | :--- |
| **Topbar Status** | Shows active node ID, IP, port, online node count (`4 / 4 Online`), and Light/Dark theme toggle. |
| **Upload Zone** | Drag-and-drop file ingestion area with progress bar and real-time entropy profiling. |
| **Distributed Content Drive** | Live table of all published files across the cluster with file size, CID, and 1-click Download button. |
| **Shard Matrix & Recovery Lab** | Visual grid showing exact shard breakdown (`D0`, `D1`, `P0`) and which physical node holds each shard. |
| **Swarm Peers Grid** | Dynamic cards showing all connected peers with heartbeat indicators, IPs, and port numbers. |
| **Live Event Log** | Real-time console streaming chunking, Galois Field encoding, and network TCP dispatch events. |

---

## 7. CLI Command Reference

You can also control the nodes directly from any command prompt:

### Start a Daemon Node:
```bash
./bin/p2p_node --daemon --port <P2P_PORT> --bind 0.0.0.0 --announce-ip <LOCAL_IP> [--bootstrap <BOOTSTRAP_IP:PORT>] --web-port <WEB_PORT>
```

### Publish a File via CLI:
```bash
./bin/p2p_node publish <FILE_PATH> [--bootstrap <IP:PORT>]
```

### Download a File via CLI:
```bash
./bin/p2p_node download <ROOT_SHA256_HASH> <OUTPUT_PATH> [--bootstrap <IP:PORT>]
```

### Inspect Connected Peers:
```bash
./bin/p2p_node peers
```

---

## 8. Troubleshooting & FAQ

#### Q: "Bootstrap peer unreachable" warning on startup?
* **Cause:** The bootstrap node hasn't been started yet, or Windows Firewall is blocking the port.
* **Fix:** Make sure Node 1 is started first, or run `ALLOW_FIREWALL.bat` on the host. The node will automatically retry every 3 seconds in the background.

#### Q: `libcrypto-3-x64.dll` missing error on Windows?
* **Fix:** Copy `third_party\openssl\bin\libcrypto-3-x64.dll` into the `bin\` folder. (Handled automatically by `START_WINDOWS_NODE.bat`).

#### Q: VMs cannot reach the Windows Host IP (`192.168.80.1`)?
* **Fix:** In VMware Workstation, go to **Edit &rarr; Virtual Network Editor**, select `VMnet8 (NAT)`, and verify the subnet IP is `192.168.80.0`. Test connectivity from Linux terminal with:
  ```bash
  ping 192.168.80.1
  ```

#### Q: How to restart everything with a clean slate?
* **Fix:** Run `PREPARE_DEMO.bat` on Windows. In Linux VMs, remove the data folder:
  ```bash
  rm -rf data/node_*
  ```
