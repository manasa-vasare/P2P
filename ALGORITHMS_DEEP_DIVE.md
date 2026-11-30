# Pure Peer-to-Peer Resilient Distributed Storage Engine
## Comprehensive Algorithmic Specification & Deep Dive

---

## Executive Summary & System Philosophy

The **Pure Peer-to-Peer Resilient Distributed Storage Engine** is an academic-grade, fully serverless distributed storage system engineered in **C++17**. It operates without any master coordinator, metadata tracker, or centralized index. 

Reliability and fault tolerance in this architecture are achieved entirely through the composition of foundational algorithms drawn from **Distributed Systems**, **Information & Coding Theory**, **Modern Cryptography**, **Computer Networks**, and **Operating Systems**.

The system architecture is partitioned into six modular, decoupled engines:
1. **E1: File & Chunking Engine**
2. **E2: Peer Communication & Membership Engine**
3. **E3: Distribution & Replication Engine**
4. **E4: Failure Detection Engine**
5. **E5: Recovery & Reconstruction Engine**
6. **E6: Metadata & Monitoring Engine**

---

```mermaid
flowchart TD
    subgraph E1["E1: File & Chunking Engine"]
        F[Raw File Stream] --> Chunk[Deterministic Block Slicing]
        Chunk --> Hash[KMAC256 / SHA-3 / SHA-256 CAS]
        Hash --> CAS[(Local Prefix-Sharded CAS)]
    end

    subgraph E5["E5: Recovery & Reconstruction Engine"]
        Chunk --> RS[Cauchy Reed-Solomon RS 3,2 Encoder]
        RS --> Shards["5 Shards: S0, S1, S2 (Data) + S3, S4 (Parity)"]
    end

    subgraph E3["E3: Distribution & Replication Engine"]
        Shards --> Kad[Kademlia XOR Metric Space Router]
        Kad --> DispHop[Parallel Scatter-Gather Peer Dispatch]
    end

    subgraph E2["E2: Peer Communication & Membership Engine"]
        Beacon[UDP Beacon Broadcast Port 7001] --> Disc[Zero-Config Neighbor Discovery]
        Disc --> Peers[(Peer Membership Table)]
        DispHop --> TCP[Framed Binary TLV over TCP]
    end

    subgraph E4["E4: Failure Detection Engine"]
        Peers --> Heartbeat[Sliding Expiration Heartbeat Sweeper]
        Heartbeat --> Alert{Peer Churn / Offline?}
        Alert -->|Loss Detected| Reconstruct[Gaussian Elimination GF 2^8 Inversion]
    end

    subgraph E6["E6: Metadata & Monitoring Engine"]
        F --> Manifest[Immutable JSON Manifest Generation]
        Manifest --> Web[Embedded HTTP Gateway Port 8081]
        Web --> Matrix[Live Shard Matrix & Recovery Lab UI]
    end

    Reconstruct -.->|Restores Missing Slices| Shards
```

---

## Engine E1: File & Chunking Engine

### 1. Deterministic Block Chunking Algorithm
* **Implementation File:** [engine/chunking/chunk_manager.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/chunking/chunk_manager.cpp)
* **Foundational Subject:** Operating Systems (File Systems & I/O Buffering)

#### Formulation & Mechanics
Incoming arbitrary file byte streams $B$ of total size $|B|$ are partitioned into fixed-size contiguous chunks $C_0, C_1, \dots, C_{n-1}$ of size $S_{\text{chunk}}$ (default: $1 \text{ MB}$ or $2 \text{ MB}$):
$$n = \left\lceil \frac{|B|}{S_{\text{chunk}}} \right\rceil, \quad C_i = B\left[i \cdot S_{\text{chunk}} \;\dots\; \min((i+1) \cdot S_{\text{chunk}} - 1, |B| - 1)\right]$$
- **Complexity:** Time $O(|B|)$, Space $O(S_{\text{chunk}})$ streaming buffer.
- **Why Fixed-Size Chunking?** Provides deterministic, parallelizable units of work for the Cauchy Reed-Solomon erasure encoder without introducing the CPU overhead of rolling polynomial Rabin fingerprints (Content-Defined Chunking).

---

### 2. Cryptographic Agile Content-Addressed Storage (CAS)
* **Implementation File:** [engine/chunking/chunk_manager.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/chunking/chunk_manager.cpp)
* **Foundational Subject:** Cryptography & Network Security

The engine implements three cryptographic hashing primitives to achieve **Cryptographic Agility**:

#### A. KMAC256 (NIST SP 800-185 on Keccak-f[1600]) — *Primary Mode*
- **Sponge Permutation:** Standard 24-round Keccak permutation on a 1600-bit state:
  $$\text{State} = A[5 \times 5 \times 64 \text{ bits}], \quad \text{Rounds} = 24$$
  Each round applies mappings: $\theta$ (parity mix), $\rho$ (bit rotation), $\pi$ (lane permutation), $\chi$ (non-linear row mapping), $\iota$ (round constant addition).
- **Customization String ($S$):** Domain separation tags are explicitly injected:
  $$S = \text{"ORBIT\_P2P\_SHARD"} \quad \text{or} \quad S = \text{"ORBIT\_P2P\_MANIFEST"}$$
  This mathematically guarantees that a manifest and a shard with identical byte payloads yield completely distinct Content Identifiers (CIDs), preventing cross-protocol substitution attacks.
- **Cluster Keying ($K$):** Embeds the Swarm Secret Key into the sponge absorption phase:
  $$\text{CID} = \text{KMAC256}(K = \text{SwarmKey}, X = \text{Data}, L = 256, S = \text{"ORBIT\_P2P\_SHARD"})$$
  Only authorized nodes in the cluster can produce and verify valid CIDs, preventing unauthorized nodes on the local network from injecting poisoned chunks.
- **Fixed Truncation ($L=256$):** Produces exactly 32 bytes (256 bits), ensuring a 1:1 isometric mapping into the Kademlia XOR metric space.

#### B. SHA-3 / SHA3-256 (NIST FIPS 202) — *Public Mode*
- 24-round Keccak sponge with capacity $c=512$ bits and rate $r=1088$ bits.
- Used when sharing public files across distinct clusters without a shared swarm secret. Immune to length-extension attacks.

#### C. SHA-256 (FIPS 180-4) — *Baseline Mode*
- Merkle-Damgård iterative compression function using $512$-bit blocks.
- Maintained for empirical performance benchmarking and backward compatibility with standard IPFS toolchains.

---

### 3. Prefix-Sharded Local Storage Algorithm
* **Implementation File:** [engine/storage/local_storage.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/storage/local_storage.cpp)
* **Foundational Subject:** Operating Systems (File System Inode Architectures)

To avoid directory linear search degradation ($O(N)$ directory lookups in Linux ext4 / Windows NTFS when folder entries exceed tens of thousands):
$$\text{StoragePath}(\text{CID}) = \texttt{"data/shards/"} + \text{CID}[0..1] + \texttt{"/"} + \text{CID}$$
- **Complexity:** Sub-directory tree distributes directory entries into 256 balanced buckets, keeping file lookup at $O(1)$.

---

## Engine E2: Peer Communication & Membership Engine

### 1. Decentralized UDP Beacon Auto-Discovery Algorithm
* **Implementation File:** [engine/network/beacon.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/network/beacon.cpp)
* **Foundational Subject:** Computer Networks (Transport Layer & Broadcast Domains)

```
[Node A] --- UDP Broadcast 255.255.255.255:7001 ---> [Subnet Switch]
                                                            |---> [Node B: Updates Registry]
                                                            |---> [Node C: Updates Registry]
```

#### Protocol Specification
Every node periodically broadcasts a lightweight heartbeat datagram to the subnet broadcast address (`255.255.255.255` on UDP port `7001`) every 3 seconds:
$$\text{BeaconPacket} = \langle \text{Magic}: \texttt{"ORBIT"}, \text{NodeID}: \text{hex[64]}, \text{TCPPort}: 7001, \text{Timestamp}: t_{\text{epoch}} \rangle$$
- **Complexity:** Broadcast overhead is $O(1)$ per node; total network overhead scales as $O(N)$ across $N$ nodes.
- **Why UDP for Discovery?** UDP is connectionless, non-blocking, and has zero handshake overhead. Dropping an occasional discovery beacon is acceptable since the next beacon will refresh the state in a few seconds.

---

### 2. Framed Binary TLV (Type-Length-Value) TCP Transport
* **Implementation File:** [engine/network/transport.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/network/transport.cpp)
* **Foundational Subject:** Computer Networks (Application Framing & Stream Slicing)

TCP provides a stream-oriented abstraction, meaning message boundaries are not preserved (packet aggregation or fragmentation). To eliminate boundary corruption during multi-megabyte shard transfers, the engine implements a strict binary framing protocol:

| Byte Offset | Field | Type | Description |
| :--- | :--- | :--- | :--- |
| `0x00 - 0x03` | Magic Header | `uint32_t` (`0x50325031` = "P2P1") | Protocol identification |
| `0x04 - 0x07` | Payload Length | `uint32_t` (Big Endian) | Size of message body $L$ |
| `0x08` | Message Opcode | `uint8_t` | Command (`STORE=0x01`, `GET=0x02`, `FIND=0x03`) |
| `0x09 - 0x09+L`| Payload | `uint8_t[L]` | Serialized chunk bytes or RPC JSON |

- **Receiver State Machine:** Reads exactly 9 bytes for the header, validates the magic bytes, parses payload length $L$, and invokes `recv()` in a loop until exactly $L$ payload bytes are buffered.

---

## Engine E3: Distribution & Replication Engine

### 1. Kademlia Distributed Hash Table (DHT) Routing
* **Implementation File:** [engine/network/routing_table.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/network/routing_table.cpp)
* **Foundational Subject:** Distributed Systems & Graph Algorithms

#### Metric Space Formulation
Kademlia interprets Node IDs and Shard CIDs as large integers in a 256-bit metric space $\{0, 1\}^{256}$. The topological distance $d(x, y)$ between two identifiers is calculated using the bitwise **XOR metric**:
$$d(x, y) = x \oplus y$$
The XOR metric satisfies all mathematical metric space properties:
1. **Identity:** $d(x, y) = 0 \iff x = y$
2. **Symmetry:** $d(x, y) = d(y, x)$
3. **Triangle Inequality:** $d(x, z) \le d(x, y) \oplus d(y, z)$

#### $k$-Bucket Structure & Eviction Algorithm
- The routing table consists of 256 lists called **$k$-buckets**, where bucket $i$ stores contacts at distance $2^i \le d < 2^{i+1}$ from the host node ($k = 20$).
- **Replacement Policy (Least-Recently-Seen):**
  When a bucket is full and a new peer $P_{\text{new}}$ is observed:
  1. The host pings the least-recently-seen peer $P_{\text{tail}}$ at the head of the bucket.
  2. If $P_{\text{tail}}$ responds, it is moved to the tail (most-recently-seen), and $P_{\text{new}}$ is discarded.
  3. If $P_{\text{tail}}$ fails to respond within timeout $\tau$, it is evicted and $P_{\text{new}}$ is inserted at the tail.
  - *Mathematical Advantage:* Statistically favors long-lived, highly stable nodes, dramatically improving network resilience against peer churn.

#### Parallel $\alpha$-Concurrent Lookup
- **Lookup Concurrency:** Parameter $\alpha = 3$.
- The node initiates concurrent queries to the $\alpha$ closest nodes to the target key. As replies return with closer contacts, the query set updates dynamically until convergence:
$$\text{Routing Lookup Complexity:} \quad O(\log N) \text{ message hops}$$

---

### 2. Scatter-Gather Shard Distribution Pipeline
* **Implementation File:** [engine/network/client.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/network/client.cpp)
* **Foundational Subject:** Distributed Computing (Scatter-Gather Workflows)

```
[Chunk C0] ---> RS(3,2) Encoder ---> Shard 0 (Data)   ===> TCP Store => Peer A
                               ---> Shard 1 (Data)   ===> TCP Store => Peer B
                               ---> Shard 2 (Data)   ===> TCP Store => Peer C
                               ---> Shard 3 (Parity) ===> TCP Store => Peer D
                               ---> Shard 4 (Parity) ===> TCP Store => Peer E
```
The node selects the 5 distinct peers whose Node IDs minimize the XOR distance to each respective shard's CID:
$$\text{TargetPeer}(S_i) = \arg\min_{p \in \text{ActivePeers}} d(p.\text{NodeID}, S_i.\text{CID})$$
All 5 transfers occur concurrently across worker threads via non-blocking TCP connections.

---

## Engine E4: Failure Detection Engine

### 1. Sliding Expiration Heartbeat Monitor
* **Implementation File:** [engine/network/peer_manager.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/network/peer_manager.cpp)
* **Foundational Subject:** Distributed Systems (Failure Detectors & Consensus Precursors)

#### State Transition Model
Peers transition across three operational states based on observed UDP beacons:

```mermaid
stateDiagram-v2
    [*] --> ACTIVE: First UDP Beacon Received
    ACTIVE --> STALE: Delta t > 6 seconds (Missed 2 Beacons)
    STALE --> ACTIVE: Fresh Beacon Received
    STALE --> DEAD: Delta t > 15 seconds (Eviction Threshold)
    DEAD --> [*]: Removed from K-Buckets & Peer Registry
```

- **Sweeper Execution:** Runs as an asynchronous background timer loop every 3 seconds.
- **Complexity:** $O(M)$ where $M$ is the number of active peers in the local routing table.

---

### 2. Cryptographic Bit-Rot Scrubbing Algorithm
* **Implementation File:** [engine/storage/local_storage.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/storage/local_storage.cpp)
* **Foundational Subject:** Information Assurance & Storage Reliability

Whenever a shard is read from disk for transfer or reconstruction:
1. The raw bytes are loaded into memory.
2. The engine recalculates the KMAC256 digest:
   $$\text{CID}_{\text{computed}} = \text{KMAC256}(\text{Data}_{\text{read}}, \text{SwarmKey}, \text{"ORBIT\_P2P\_SHARD"})$$
3. If $\text{CID}_{\text{computed}} \neq \text{CID}_{\text{expected}}$, the read fails immediately with an integrity exception, preventing corrupted or tampered shards from entering the reconstruction pipeline.

---

## Engine E5: Recovery & Reconstruction Engine

### 1. Finite Field Arithmetic over $GF(2^8)$
* **Implementation File:** [engine/redundancy/galois_field.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/redundancy/galois_field.cpp)
* **Foundational Subject:** Abstract Algebra & Coding Theory

All erasure coding calculations are performed over the finite field $GF(2^8)$ (Galois Field of 256 elements):
- **Addition & Subtraction:** Bitwise XOR:
  $$a \oplus b = a + b \pmod 2$$
- **Multiplication:** Polynomial multiplication modulo the irreducible primitive polynomial:
  $$P(x) = x^8 + x^4 + x^3 + x^2 + 1 \quad (\texttt{0x11D})$$
- **High-Speed Log/Anti-Log Lookup Tables:** To avoid expensive polynomial long division at runtime, the engine precomputes two static 256-byte lookup tables:
  $$\text{Table}_{\log}[\alpha^i] = i, \quad \text{Table}_{\exp}[i] = \alpha^i$$
  Multiplication for $a, b \neq 0$ is evaluated in $O(1)$ time:
  $$a \cdot b = \text{Table}_{\exp}\left[(\text{Table}_{\log}[a] + \text{Table}_{\log}[b]) \pmod{255}\right]$$
  Division is evaluated as:
  $$a / b = \text{Table}_{\exp}\left[(\text{Table}_{\log}[a] - \text{Table}_{\log}[b] + 255) \pmod{255}\right]$$

---

### 2. Cauchy Reed-Solomon $RS(K=3, M=2)$ Coding
* **Implementation File:** [engine/redundancy/reed_solomon.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/redundancy/reed_solomon.cpp)
* **Foundational Subject:** Information & Coding Theory

#### Cauchy Matrix Construction
Unlike standard Vandermonde matrices which can suffer from singular sub-matrices and numerical instability, a **Cauchy Matrix** guarantees that **every possible square sub-matrix is non-singular and invertible**.

For $K=3$ data chunks and $M=2$ parity chunks, we select disjoint sets $X = \{x_0, x_1\}$ and $Y = \{y_0, y_1, y_2\}$ in $GF(2^8)$. The Cauchy generator matrix $A$ has elements:
$$A_{i,j} = \frac{1}{x_i \oplus y_j} \quad \text{in } GF(2^8)$$

The full systematic encoding matrix $G$ of size $(K+M) \times K = 5 \times 3$ is:
$$G = \begin{bmatrix} I_{3 \times 3} \\ A_{2 \times 3} \end{bmatrix} = \begin{bmatrix} 
1 & 0 & 0 \\ 
0 & 1 & 0 \\ 
0 & 0 & 1 \\ 
a_{0,0} & a_{0,1} & a_{0,2} \\ 
a_{1,0} & a_{1,1} & a_{1,2} 
\end{bmatrix}$$

#### Encoding Step
The 5 encoded shards $S = [S_0, S_1, S_2, S_3, S_4]^T$ are computed via matrix-vector multiplication:
$$S = G \cdot [D_0, D_1, D_2]^T$$
- Shards $S_0, S_1, S_2$ are identical to the original data (systematic code).
- Shards $S_3, S_4$ are mathematical parity combinations computed over $GF(2^8)$.

#### Reconstruction Step (Gaussian Elimination over $GF(2^8)$)
Suppose any two nodes fail (e.g., Data Shards $D_0$ and $D_1$ are lost, but $D_2, P_0, P_1$ survive).
1. The engine constructs a $3 \times 3$ matrix $G'$ by extracting the 3 rows of $G$ corresponding to the surviving shards:
   $$S_{\text{surviving}} = G' \cdot D$$
2. Since $G$ is a Cauchy systematic matrix, $G'$ is guaranteed to have non-zero determinant ($\det(G') \neq 0$).
3. The engine computes $(G')^{-1}$ using **Gaussian Elimination over $GF(2^8)$** with row reduction:
   $$D = (G')^{-1} \cdot S_{\text{surviving}}$$
4. The lost original chunks $D_0, D_1$ are restored.

- **Storage Efficiency:** Tolerates 2 node failures with only **$66.7\%$ storage overhead** ($5/3 = 1.667\times$), compared to conventional $3\times$ replication ($200\%$ overhead).

---

## Engine E6: Metadata & Monitoring Engine

### 1. Immutable JSON Manifest Generation
* **Implementation File:** [engine/chunking/chunk_manager.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/chunking/chunk_manager.cpp)
* **Foundational Subject:** Distributed Systems (Metadata & Self-Describing Schemas)

Files are indexed by an immutable JSON manifest detailing their structure:
```json
{
  "filename": "dataset.bin",
  "file_size": 3145728,
  "chunk_size": 1048576,
  "total_chunks": 3,
  "redundancy": { "k": 3, "m": 2, "scheme": "cauchy_rs" },
  "shards": [
    { "index": 0, "cid": "a1b2c3...kmac256", "type": "data" },
    { "index": 1, "cid": "d4e5f6...kmac256", "type": "data" },
    { "index": 2, "cid": "789abc...kmac256", "type": "data" },
    { "index": 3, "cid": "def012...kmac256", "type": "parity" },
    { "index": 4, "cid": "345678...kmac256", "type": "parity" }
  ]
}
```
The manifest itself is hashed using KMAC256 with domain tag `"ORBIT_P2P_MANIFEST"` to produce the **Root File CID**. A client only needs this single 256-bit hash to verify and reassemble the entire file.

---

### 2. Multi-Threaded Non-Blocking Web Server Pipeline
* **Implementation File:** [engine/http/http_server.cpp](file:///c:/Users/manas/Downloads/P2P-Resilient-File-Storage-Engine/engine/http/http_server.cpp)
* **Foundational Subject:** Operating Systems (Concurrency, Synchronization, & Thread Pools)

- Implements an embedded HTTP/1.1 TCP server listening on port `8081`.
- **Producer-Consumer Worker Pattern:** Incoming TCP client connections are accepted on the main thread and dispatched to worker threads via a synchronized task queue guarded by `std::mutex` and `std::condition_variable`.
- **Zero-Copy Streaming:** Large file download streams read directly from disk into socket buffers, avoiding unnecessary user-space memory duplication.

---

## Summary Matrix of Algorithms Across Engines

| Engine | Primary Algorithms | Mathematical / Theoretical Basis | Time Complexity | Space Complexity |
| :--- | :--- | :--- | :--- | :--- |
| **E1: File & Chunking** | Deterministic Slicing, KMAC256, SHA3-256, Prefix Directory CAS | NIST SP 800-185, Keccak-f[1600] 24-round sponge permutation | $O(|B|)$ | $O(S_{\text{chunk}})$ |
| **E2: Peer Comm & Membership** | UDP Beacon Broadcast, TLV Binary Protocol Framing | Network Socket Framing, State Machine Tracking | $O(1)$ per node | $O(M)$ peer contacts |
| **E3: Distribution & Replication** | Kademlia XOR Metric Space, $k$-Bucket Replacement, $\alpha$-Concurrent Lookup | Tree metric $d(x,y) = x \oplus y$, Graph Traversal | $O(\log N)$ hops | $O(k \cdot \log N)$ |
| **E4: Failure Detection** | Sliding Expiration Sweeper, Bit-Rot Scrubbing | Exponential Timeout Window, Integrity Verification | $O(M)$ sweep | $O(1)$ |
| **E5: Recovery & Reconstruction** | Cauchy RS $(3,2)$, Galois Field $GF(2^8)$, Gaussian Elimination | Finite Field Algebra $x^8+x^4+x^3+x^2+1$, Invertible Cauchy Matrices | Encode: $O(K \cdot M \cdot B)$<br>Invert: $O(K^3)$ | $O(K \cdot M)$ table footprint |
| **E6: Metadata & Monitoring** | Manifest Hashing, Thread-Safe Task Queue, Telemetry Aggregation | Producer-Consumer Synchronization, JSON AST | $O(1)$ dispatch | $O(T)$ queued tasks |

---

## Academic Viva & Faculty Defense Q&A

### Q1: "Why use Cauchy Reed-Solomon instead of simple $3\times$ replication?"
> **Answer:** *"Triple replication incurs a 200% storage overhead (300% total data stored) to survive 2 peer failures. Cauchy Reed-Solomon RS(3,2) achieves the exact same fault tolerance (surviving any 2 simultaneous peer losses) with only 66.7% storage overhead (166.7% total data stored), saving over 57% of network and disk resources."*

### Q2: "Why is the XOR metric used in Kademlia instead of Euclidean or geographic distance?"
> **Answer:** *"The XOR metric $d(x,y) = x \oplus y$ provides unidirectional routing: for any point $x$ and distance $\Delta$, there exists exactly one point $y$ such that $d(x,y) = \Delta$. This guarantees that queries converge deterministically without routing loops, while naturally matching bitwise cryptographic hash outputs."*

### Q3: "Why did you implement KMAC256 in addition to standard SHA-256?"
> **Answer:** *"Standard SHA-256 is unkeyed and vulnerable to length-extension attacks. In a peer-to-peer Wi-Fi network, any unauthorized node could inject fake chunks. KMAC256 (NIST SP 800-185) ingests our Swarm Secret Key and injects domain separation strings (`ORBIT_P2P_SHARD`). This mathematically guarantees that only cluster peers can generate valid chunk CIDs and prevents cross-namespace collision attacks."*

### Q4: "Where do you use UDP versus TCP, and why?"
> **Answer:** *"We use UDP solely for neighbor auto-discovery on port 7001 because beacons are lightweight, periodic, and connectionless—an occasional dropped packet has no consequence. In contrast, all shard transfers, Kademlia RPCs, and the Web UI use TCP because Reed-Solomon reconstruction requires 100% bit-exact transmission; a single dropped byte would cause matrix reconstruction to fail."*
