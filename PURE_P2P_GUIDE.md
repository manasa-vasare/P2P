# Pure Peer-to-Peer Resilient Distributed Storage Engine

A fully decentralized, serverless C++17 distributed storage and self-healing engine. Every running node is a symmetric peer acting as storage provider, router, and client simultaneously.

---

## 1. Key Architectural Features

- **Zero Central Coordinator:** No `controller.exe` single point of failure. Nodes discover and route requests peer-to-peer.
- **Kademlia-Style Distributed Hash Table (DHT):**
  - 256-bit Node IDs with XOR distance metric (`d(x, y) = x ^ y`).
  - $k$-bucket routing table structure for $O(\log N)$ peer lookups.
  - Decentralized provider records (`P2P_ANNOUNCE_SHARD` and `P2P_GET_PROVIDERS`).
  - Replicated file manifests stored across the closest nodes in the key space.
- **Dynamic Adaptive Chunking (DACA) & Systematic Reed-Solomon:**
  - Files are dynamically sliced and encoded using $RS(k+m, k)$ (default $RS(3,2)$: 2 data shards, 1 parity shard per stripe).
  - Any 2 surviving shards in a stripe restore the original stripe.
- **Autonomous Decentralized Durability Scrubbing:**
  - Background repair thread detects dead/missing shard providers and rebuilds missing shards on replacement peers using in-memory Galois field decoding without central coordination.
- **Cryptographic Content Addressing:**
  - Every file is addressed by its SHA-256 root hash. Every shard is validated against bit-rot on transfer.

---

## 2. Quick Start

### Build the Node Binary
From PowerShell:
```powershell
.\build_p2p.ps1
```
This compiles `bin\p2p_node.exe` with GCC/MinGW (C++17, OpenSSL EVP SHA-256, Winsock2, BCrypt).

---

## 3. Automated Test Suite

Run the full end-to-end multi-node cluster verification:
```powershell
powershell -ExecutionPolicy Bypass -File .\test_pure_p2p.ps1
```
### What the Test Proves:
1. Spawns 3 independent P2P nodes on ports `7001`, `7002`, `7003` which dynamically bootstrap each other into a DHT.
2. Ingests and publishes a multi-stripe file through Node 1 (encodes with Reed-Solomon and distributes shards to closest peers).
3. **Simulates a hard peer failure**: forcefully terminates Node 2 (`Stop-Process -Force`), rendering all its held shards dead.
4. Downloads the file through Node 3: Node 3 discovers that Node 2 is dead, fetches the surviving data and parity shards, and executes **in-memory Reed-Solomon reconstruction**.
5. Verifies 100% bit-identical file restoration matching the original SHA-256 digest.

---

## 4. Manual Interactive Cluster Usage

### Terminal 1: Start Bootstrap Node (Port 6001)
```powershell
.\bin\p2p_node.exe --port 6001 --storage data/node_6001
```

### Terminal 2: Start Second Node (Port 6002, bootstrapped from 6001)
```powershell
.\bin\p2p_node.exe --port 6002 --storage data/node_6002 --bootstrap 127.0.0.1:6001
```

### Terminal 3: Start Third Node (Port 6003, bootstrapped from 6001)
```powershell
.\bin\p2p_node.exe --port 6003 --storage data/node_6003 --bootstrap 127.0.0.1:6001
```

### Commands inside any Node Shell:
- `publish <filepath>`: Chunks, encodes with RS, distributes shards to DHT peers, and prints the root content hash.
- `download <file_hash> <output_path>`: Pulls shards from DHT providers, executes RS decoding if peers are offline, and reconstructs the file.
- `peers`: Inspects the local Kademlia routing table and known active nodes.
- `ping <ip> <port>`: Pings another node directly.
- `shards`: Lists all raw chunk files stored on this node's disk.
- `files`: Lists file content hashes published or cached by this node.
- `repair`: Triggers an immediate durability scrubbing pass.
- `help` / `exit`.
