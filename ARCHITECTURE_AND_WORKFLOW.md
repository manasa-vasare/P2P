# Pure P2P Resilient Distributed Storage Engine
## Comprehensive Architectural & Workflow Deep Dive

This document provides a comprehensive, component-by-component architectural dissection and end-to-end execution walkthrough of the **Pure Peer-to-Peer Resilient Distributed Storage Engine** implemented in modern **C++17**.

---

## 1. System Architecture & High-Level Philosophy

The system is a **serverless, decentralized, content-addressed storage (CAS) engine** designed to run seamlessly across heterogeneous physical edge devices (Windows laptops, Linux machines, and Android smartphones/tablets via Termux).

There is **zero central coordinator, zero master node, and zero central database**. Every participating machine runs an identical unified binary containing all six core architectural engines:

```
┌─────────────────────────────────────────────────────────────────────────────────────────────────┐
│                                   UNIFIED P2P NODE BINARY                                       │
│                                                                                                 │
│  ┌─────────────────────────┐  ┌─────────────────────────┐  ┌─────────────────────────────────┐  │
│  │   ENGINE E1: INGESTION  │  │    ENGINE E3: CODEC     │  │   ENGINE E2: P2P TOPOLOGY       │  │
│  │  • DACA Dynamic Slicing │  │  • Cauchy RS(3,2) Codec │  │  • Kademlia 256-bit DHT Mesh    │  │
│  │  • Shannon Entropy Calc │  │  • Galois Field GF(2⁸)  │  │  • XOR Distance Metric          │  │
│  │  • SHA-256 CAS Digests  │  │  • Log/Exp Fast Tables  │  │  • UDP Broadcast Beacon (7099)  │  │
│  └────────────┬────────────┘  └────────────┬────────────┘  │  • Continuous Gossip Exchange   │  │
│               │                            │               └────────────────┬────────────────┘  │
│               └────────────────────────────┼────────────────────────────────┘                   │
│                                            ▼                                                    │
│  ┌───────────────────────────────────────────────────────────────────────────────────────────┐  │
│  │                 ENGINE E4: RECONSTRUCTION & AUTONOMOUS DURABILITY WATCHER                 │  │
│  │  • Quorum Gathering (k=2)                 • In-Memory Cauchy Matrix Inversion             │  │
│  │  • Background Data Scrubbing Thread       • Cryptographic CAS Bit-Perfect Verification   │  │
│  └─────────────────────────────────────────┬─────────────────────────────────────────────────┘  │
│                                            ▼                                                    │
│  ┌───────────────────────────────────────────────────────────────────────────────────────────┐  │
│  │                 ENGINE E5: ZERO-DEPENDENCY WIRE PROTOCOL & SOCKET RUNTIME                 │  │
│  │  • Length-Prefixed Binary Framing (0x50325021)    • Non-Blocking TCP Multi-Threaded I/O   │  │
│  └─────────────────────────────────────────┬─────────────────────────────────────────────────┘  │
│                                            ▼                                                    │
│  ┌───────────────────────────────────────────────────────────────────────────────────────────┐  │
│  │                 ENGINE E6: EMBEDDED WEB GATEWAY & EVALUATION DASHBOARD                    │  │
│  │  • Embedded C++ HTTP Microserver         • Dynamic REST APIs (/api/status, /api/repair)  │  │
│  │  • Live Shard Placement Matrix           • Interactive Cauchy RS(3,2) Recovery Lab        │  │
│  └───────────────────────────────────────────────────────────────────────────────────────────┘  │
└─────────────────────────────────────────────────────────────────────────────────────────────────┘
```

---

## 2. Engine-by-Engine Deep Dive

### Engine E1: Data Slicing, Shannon Entropy & Content-Addressing (CAS)
* **Code Location:** `engine/coding/adaptive_chunker.hpp`, `adaptive_chunker.cpp`, `engine/chunking/chunk_manager.cpp`
* **Purpose:** Ingests raw data streams, computes cryptographic fingerprints, analyzes information compressibility, and dynamically divides files into stripe-aligned blocks.

#### 1. Cryptographic Content-Addressed Storage (CAS)
Every ingested file receives an immutable **256-bit SHA-256 hash** ($CID$):
$$\text{CID} = \text{SHA-256}(\text{Raw File Bytes})$$
This digest serves as the global lookup address in the Kademlia DHT. If even one byte of a file changes, its CID changes completely, guaranteeing cryptographic immutability and tamper-detection.

#### 2. Shannon Entropy Profiling
Before slicing, the engine profiles the first 64 KB of data to measure its Shannon entropy in bits per byte:
$$H(X) = - \sum_{i=0}^{255} P(x_i) \log_2 P(x_i)$$
* **$H < 4.5$ bits/byte:** Highly redundant/compressible (text, CSV, uncompressed logs).
* **$H > 7.5$ bits/byte:** High-entropy/random binary streams (encrypted archives, compressed media).
* **$4.5 \le H \le 7.5$ bits/byte:** Standard structured binary data.

#### 3. DACA (Dynamic Adaptive Chunking Algorithm)
Instead of hardcoding a rigid chunk size that causes excessive padding on small files, DACA selects an optimal shard size:
* $\text{File Size} < 256\text{ KB} \implies \text{Shard Size} = 64\text{ KB}$
* $\text{File Size} < 16\text{ MB} \implies \text{Shard Size} = 256\text{ KB}$
* $\text{File Size} < 1\text{ GB} \implies \text{Shard Size} = 1\text{ MB}$
* $\text{File Size} \ge 1\text{ GB} \implies \text{Shard Size} = 4\text{ MB}$

The file is divided into stripes of $k=2$ data shards. If the final stripe has fewer bytes than $k \times \text{shard\_size}$, the tail is zero-padded during Reed-Solomon matrix multiplication, and the exact original size is recorded in the manifest so the padding is cleanly trimmed upon reconstruction.

---

### Engine E2: Distributed Routing, Kademlia DHT & LAN Auto-Discovery
* **Code Location:** `engine/dht/dht_id.hpp`, `dht_id.cpp`, `engine/dht/routing_table.hpp`, `routing_table.cpp`, `engine/p2p/p2p_node.cpp`
* **Purpose:** Maintains the fully decentralized 256-bit overlay mesh, routes messages in $O(\log N)$ hops, and enables zero-configuration LAN node discovery.

```
       Kademlia 256-bit Metric Space (XOR Metric: d(x,y) = x ⊕ y)
  ────────────────────────────────────────────────────────────────────
  Node 000...      Node 010...         Node 100...       Node 111...
       │                │                   │                 │
       ▼                ▼                   ▼                 ▼
  ┌─────────┐      ┌─────────┐         ┌─────────┐       ┌─────────┐
  │Bucket 0 │      │Bucket 1 │   ...   │Bucket i │  ...  │Bucket255│
  │[Head-Tail]     │[Head-Tail]        │[Head-Tail]      │[Head-Tail]
  └─────────┘      └─────────┘         └─────────┘       └─────────┘
```

#### 1. 256-Bit XOR Metric Space
Traditional Kademlia uses a 160-bit SHA-1 space. Our engine uses a **256-bit address space**, creating a 1:1 mathematical alignment between Node IDs and file SHA-256 hashes.
Distance between any two entities (nodes or content hashes) is defined by bitwise XOR:
$$d(x, y) = x \oplus y$$
* **Identity:** $d(x, x) = 0$
* **Symmetry:** $d(x, y) = d(y, x)$
* **Triangle Inequality:** $d(x, z) \le d(x, y) \oplus d(y, z)$

#### 2. K-Bucket Routing Table Structure
* The routing table maintains **256 buckets**, corresponding to the Common Prefix Length (CPL) between `self_id` and the remote `node_id`:
  $$\text{bucket\_index} = \text{common\_prefix\_length}(\text{self\_id}, \text{node\_id})$$
* Each bucket holds up to $k = 8$ contacts (`K_BUCKET_SIZE`).
* **Least-Recently-Seen (LRS) Policy:** When a bucket is full, the oldest node at the head is checked; if stale, it is replaced by the newest contact at the tail.

#### 3. Dual Physical Endpoint Deduplication (Custom Innovation)
In a mobile/Wi-Fi environment, when a node restarts, it generates a new random Node ID. Standard Kademlia would treat this as a brand-new node and keep the stale record.
Our custom adaptation in `RoutingTable::add_or_update`:
```cpp
// Search all buckets for duplicate IP:Port endpoints
for (auto& b : buckets_) {
    for (auto it = b.begin(); it != b.end(); ++it) {
        if (it->ip == contact.ip && it->port == contact.port && it->id != contact.id) {
            b.erase(it); // Erase stale ghost contact
            break;
        }
    }
}
```
Furthermore, the engine detects and prunes host-only virtual adapter subnets (such as VMware `192.168.80.*` and `192.168.110.*` or VirtualBox `192.168.56.*`) when running on a physical Wi-Fi LAN (`192.168.1.*`).

#### 4. Zero-Configuration UDP Beacon Auto-Discovery (`port 7099`)
To eliminate manual IP typing on edge laptops and tablets, `UDPBeacon` runs in a dedicated thread:
1. Every 2 seconds, the node broadcasts a lightweight UDP datagram to `255.255.255.255:7099`:
   $$\text{"ORBIT\_P2P\_BEACON:"} + \text{TCP\_PORT} + \text{":"} + \text{NODE\_ID\_HEX}$$
2. Any receiving peer inspects the sender's IP from `recvfrom()`.
3. If the beacon is from a different peer, it immediately records the contact in its routing table and sends a reciprocal `P2P_PING` over TCP.

#### 5. Continuous Reciprocal Gossip Protocol
Every 3 seconds, a background gossip thread (`gossip_thread_`) runs two passes:
1. **Bootstrap Reconnection:** Retries known bootstrap nodes in case of transient network dropouts.
2. **Contact Exchange:** Queries random active peers via `P2P_FIND_NODE` for nodes close to `self_id`. The returned contacts are merged into the local routing table, ensuring that even if node C joins late, nodes A, B, and C discover each other within seconds.

---

### Engine E3: Cauchy Reed-Solomon Erasure Coding ($RS(3,2)$)
* **Code Location:** `engine/coding/gf256.hpp`, `gf256.cpp`, `engine/coding/reed_solomon.hpp`, `reed_solomon.cpp`
* **Purpose:** Provides mathematical fault tolerance, encoding 2 data shards into 1 parity shard per stripe ($RS(3,2)$), allowing complete data reconstruction if any node fails.

```
       Systematic Cauchy Generator Matrix (K=2, M=1)
   ┌───────────────────────┐
   │ 1   0 │ (Data Row D0) │   ┌───────┐     ┌───────────────┐
   │ 0   1 │ (Data Row D1) │ × │ D0[b] │  =  │ D0[b] (Data)  │
   │───────│               │   │ D1[b] │     │ D1[b] (Data)  │
   │c0  c1 │ (Parity Row P0│   └───────┘     │ P0[b] (Parity)│
   └───────────────────────┘                 └───────────────┘
```

#### 1. Galois Field Finite Arithmetic over $GF(2^8)$
All coding operations occur in the Galois Field $GF(2^8)$ using the irreducible primitive polynomial:
$$P(x) = x^8 + x^4 + x^3 + x^2 + 1 \quad (\mathbf{0x11D})$$
* **Addition and Subtraction:** Equivalent to bitwise XOR:
  $$a \oplus b$$
* **Multiplication and Division:** Implemented via precomputed $256$-entry `log` and $512$-entry `exp` (anti-log) lookup tables:
  $$a \otimes b = \text{exp}[\text{log}[a] + \text{log}[b]]$$
  $$a \oslash b = \text{exp}[(\text{log}[a] + 255 - \text{log}[b]) \pmod{255}]$$
  This reduces complex polynomial field operations to $O(1)$ memory lookups.

#### 2. Systematic Cauchy Generator Matrix
Unlike Vandermonde matrices which can suffer from singular submatrices, our engine uses a **Cauchy Matrix** where:
$$A_{i, j} = \frac{1}{X_i \oplus Y_j} \pmod{P(x)}$$
* The top $k \times k$ block is the identity matrix $\mathbf{I}_k$, meaning data shards $D_0, \dots, D_{k-1}$ remain in plaintext (zero encoding CPU overhead on clean reads).
* The bottom $m \times k$ block contains Cauchy parity coefficients:
  $$P_0 = (c_0 \otimes D_0) \oplus (c_1 \otimes D_1)$$
  where $c_0 = \text{0x8E}$ and $c_1 = \text{0x71}$.

---

### Engine E4: File Reconstruction, Durability Watcher & Self-Healing
* **Code Location:** `engine/p2p/p2p_node.cpp` (functions `download_file` and `perform_scrub_and_repair`)
* **Purpose:** Handles distributed shard retrieval, in-memory matrix inversion for lost chunks, cryptographic integrity verification, and autonomous background self-healing.

#### 1. Quorum Gathering & Fault Detection
During file download or background scrubbing, for each stripe:
1. The engine checks local disk storage for shards $D_0, D_1, P_0$.
2. For missing shards, it queries the Kademlia DHT for registered providers (`P2P_GET_PROVIDERS`).
3. It retrieves chunks over TCP sockets, validating each against its manifest SHA-256 hash.
4. **Durability Check:**
   * If $\text{surviving shards} < k$ ($< 2$): The stripe is permanently unrecoverable.
   * If $\text{surviving shards} \ge k$ ($= 2$ or $3$): The stripe is **100% mathematically recoverable**.

#### 2. In-Memory Cauchy Matrix Inversion
When a data shard (e.g., $D_0$) is missing, but $D_1$ and $P_0$ are available:
1. The engine forms the $2 \times 2$ submatrix $\mathbf{A}$ corresponding to the surviving rows:
   $$\mathbf{A} = \begin{bmatrix} 0 & 1 \\ c_0 & c_1 \end{bmatrix}$$
2. It inverts $\mathbf{A}$ using Gauss-Jordan elimination over $GF(2^8)$ to obtain $\mathbf{A}^{-1}$:
   $$\mathbf{A}^{-1} = \begin{bmatrix} c_0^{-1} \otimes c_1 & c_0^{-1} \\ 1 & 0 \end{bmatrix}$$
3. It multiplies $\mathbf{A}^{-1}$ by the surviving shard bytes:
   $$D_0 = (c_0^{-1} \otimes c_1 \otimes D_1) \oplus (c_0^{-1} \otimes P_0)$$
4. The lost shard $D_0$ is reconstructed byte-for-byte in memory.

#### 3. Cryptographic Verification
After reconstructing all stripes:
1. DACA trims any zero-padding at the tail of the last stripe to restore the exact original byte count.
2. The engine recalculates the root SHA-256 hash of the reconstructed file.
3. If $\text{SHA-256}_{\text{Reconstructed}} == \text{CID}_{\text{Manifest}}$, the file is declared **100% Bit-Perfect** and written to disk.

#### 4. Autonomous Background Durability Watcher (`repair_thread_`)
A dedicated background thread runs every 10 seconds:
```
Manifest Inspection ──► Missing Shards? ──► Quorum (k=2) Available? ──► RS Reconstruction ──► Re-Dispersal to Mesh
```
1. Crawls all known manifests in `dht_manifests_`.
2. Probes peer reachability for each stored shard.
3. If a peer died, health drops to $66\%$.
4. The watcher reconstructs the missing shard in RAM, locates the closest healthy online DHT node via `routing_table_.find_closest_nodes()`, and pushes the reconstructed shard over TCP (`rpc_store_chunk`), restoring cluster durability to $100\%$ without human intervention.

---

### Engine E5: Zero-Dependency Wire Protocol & Socket Runtime
* **Code Location:** `engine/communication/protocol.hpp`, `protocol.cpp`, `tcp_server.hpp`, `tcp_server.cpp`, `tcp_client.hpp`, `tcp_client.cpp`
* **Purpose:** Provides custom length-prefixed binary framing over cross-platform TCP sockets without external networking frameworks (no Boost, no gRPC).

#### Binary Frame Layout:
```
┌─────────────────┬───────────────────┬────────────────────┬─────────────────┬─────────────────┐
│ Magic (4 Bytes) │ Header Len (4 B)  │ Payload Len (8 B)  │ JSON Header (N) │ Binary Body (M) │
│   0x50325021    │   (Big-Endian)    │    (Big-Endian)    │  Control / Meta │ Raw Shard Bytes │
└─────────────────┴───────────────────┴────────────────────┴─────────────────┴─────────────────┘
```
* **Magic Header:** `0x50325021` (`P2P!` in ASCII) prevents protocol desynchronization.
* **Header Length:** Size of the UTF-8 JSON control packet.
* **Payload Length:** Size of the raw binary shard (avoids Base64 encoding overhead).
* **Cross-Platform Abstraction:** Native `winsock2` (`WSASocket`, `WSAStartup`) on Windows and POSIX Berkeley Sockets (`sys/socket.h`) on Linux/Android.

---

### Engine E6: Embedded Web Gateway & Evaluation Dashboard
* **Code Location:** `engine/web/p2p_http_server.hpp`, `p2p_http_server.cpp`, `web/index.html`
* **Purpose:** Serves the interactive user dashboard locally on each node and exposes REST APIs for live cluster telemetry.

#### Key Endpoints:
* `GET /api/status`: Returns Node ID, announce IP, listening port, known DHT peers, and stored shard list.
* `GET /api/files`: Returns all file manifests in the cluster with shard locations and SHA-256 hashes.
* `POST /api/publish`: Ingests multipart or binary file upload, triggering E1 $\rightarrow$ E3 $\rightarrow$ E2.
* `GET /api/download?hash=<CID>`: Triggers E2 provider resolution and E4 reconstruction.
* `POST /api/repair`: Triggers an on-demand pass of the E4 Durability Watcher.

---

## 3. End-to-End Execution Workflows

### Workflow A: Zero-Config Swarm Formation
```mermaid
sequenceDiagram
    autonumber
    participant Laptop as Laptop (192.168.1.8:7001)
    participant UDP as LAN Broadcast (UDP 7099)
    participant Tablet as Tablet (192.168.1.5:7004)

    Laptop->>UDP: Broadcast Beacon (7001, Laptop_DHT_ID)
    Tablet->>UDP: Broadcast Beacon (7004, Tablet_DHT_ID)
    UDP-->>Tablet: Receives Laptop Beacon (from 192.168.1.8)
    UDP-->>Laptop: Receives Tablet Beacon (from 192.168.1.5)
    Tablet->>Laptop: TCP P2P_PING (Sender: 192.168.1.5:7004)
    Laptop-->>Tablet: TCP P2P_PONG (Sender: 192.168.1.8:7001)
    Note over Laptop,Tablet: Both nodes update Kademlia Routing Tables.<br/>Mesh is established with 0 manual configuration.
```

---

### Workflow B: File Ingestion & Dispersal Pipeline
```mermaid
sequenceDiagram
    autonumber
    participant User as User / Browser
    participant Host as Host Node (192.168.1.8)
    participant Codec as Cauchy RS(3,2)
    participant DHT as Kademlia DHT
    participant Remote as Remote Peer (192.168.1.5)

    User->>Host: Upload File via Web Dashboard
    Host->>Host: E1: Compute Root SHA-256 CID & Shannon Entropy
    Host->>Host: E1: DACA Slicing into Stripes (k=2)
    Host->>Codec: E3: Encode Stripe (D0, D1) -> Generate Parity P0
    Codec-->>Host: Shards D0, D1, P0 ready
    Host->>Host: Store Shard D0 on Local Disk
    Host->>Remote: E5/E2: STORE_CHUNK(Shard D1, SHA-256)
    Remote-->>Host: STORE_ACK(ok=true)
    Host->>Remote: E5/E2: STORE_CHUNK(Parity P0, SHA-256)
    Remote-->>Host: STORE_ACK(ok=true)
    Host->>DHT: E2: Replicate Manifest across Closest DHT Nodes
    Host-->>User: File Published! Root Hash: CID
```

---

### Workflow C: Chaos Node Failure & Bit-Perfect Reconstruction
```mermaid
sequenceDiagram
    autonumber
    participant User as Evaluator / User
    participant Host as Healthy Node (192.168.1.8)
    participant Remote as Failed Peer (192.168.1.5)
    participant Codec as Cauchy RS Engine

    User->>Host: Request Download (CID)
    Host->>Host: Resolve Manifest from Local/DHT Cache
    Host->>Host: Load Shard D0 from Local Disk [LOCAL HIT]
    Host->>Remote: GET_CHUNK(Shard D1)
    Remote-->>Host: Connection Refused / Timeout (Node Dead!)
    Note over Host: Missing Shard D1 detected! Quorum check: Available = {D0, P0} (Count=2 >= k=2)
    Host->>Host: Load Parity Shard P0 [LOCAL / REMOTE HIT]
    Host->>Codec: E4: Invoke RS Inversion: A⁻¹ × [D0, P0]ᵀ
    Codec-->>Host: Restored Shard D1 in RAM
    Host->>Host: Reassemble Stripe (D0 + D1) & Trim DACA Padding
    Host->>Host: Recalculate SHA-256 Root Hash
    Note over Host: SHA-256 Matches Manifest 100%!
    Host-->>User: Download Verified & Completed Bit-Perfect!
```

---

## 4. Key Defense Arguments for Your Viva / Evaluation

1. **Why not centralized storage (like AWS S3 or Google Drive)?**
   * *Answer:* Centralized storage introduces single points of failure, subscription costs, and vendor lock-in. Our engine is completely autonomous, serverless, and self-healing.
2. **Why Cauchy Reed-Solomon over Vandermonde Reed-Solomon?**
   * *Answer:* Standard Vandermonde matrices can have submatrices with zero determinants in finite fields, causing reconstruction to crash. Cauchy matrices guarantee that every submatrix is invertible.
3. **Why 256-bit Kademlia instead of standard 160-bit?**
   * *Answer:* Standard Kademlia uses 160-bit SHA-1. We upgraded the address space to 256-bit to directly unify node addressing with SHA-256 Content-Addressed Storage (CAS).
4. **How does the system handle nodes dropping and rejoining dynamically?**
   * *Answer:* The engine combines UDP broadcast beaconing, continuous 3-second reciprocal gossip, physical endpoint deduplication, and a background Durability Watcher that automatically detects degraded stripes and reconstructs lost shards before data loss occurs.
