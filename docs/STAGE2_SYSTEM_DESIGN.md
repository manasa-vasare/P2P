# Stage 2 – System Design
### Pure Peer-to-Peer Resilient Distributed Storage Engine

---

## 1. Architecture

![Fig 1. High-Level System Architecture & Component Interaction](diagrams/fig1_architecture.svg)
*Fig 1. High-Level System Architecture & Component Interaction*

- **100% Pure Peer-to-Peer serverless mesh topology** eliminating central coordinator single points of failure (SPOF); every node executes symmetric routing, storage, publishing, and recovery duties.
- **256-bit Kademlia Distributed Hash Table (DHT)** utilizing XOR metric routing ($d(x, y) = x \oplus y$) for $O(\log N)$ decentralized peer and shard discovery.
- **Dynamic Adaptive Chunking Algorithm (DACA)** dynamically scaling shard boundaries from 64 KB to 8 MB based on file scale to maximize TCP throughput and minimize framing overhead.
- **Systematic Cauchy Reed–Solomon RS(3,2) erasure coding over GF(256)** cutting storage overhead to 50% compared to 200% in $3\times$ replication while guaranteeing identical fault resilience.
- **In-memory Galois Field Gauss–Jordan matrix inversion** for real-time sub-microsecond degraded shard reconstruction when peer nodes fail.
- **Cryptographic Content-Addressed Storage (CAS) using Custom DSSH:** From-scratch 24-round Keccak-f[1600] Sponge Hash with zero external OpenSSL dependencies for end-to-end bit-rot detection.
- **Autonomous decentralized background durability scrubbing daemon** for proactive self-healing without master coordination.
- **Non-blocking asynchronous TCP wire protocol** with custom big-endian framing separating JSON control headers from raw binary payloads.

---

## 2. Data Design

![Fig 2. Decentralized Data Design, Manifest Schema & Storage Model](diagrams/fig2_data_design.svg)
*Fig 2. Decentralized Data Design, Manifest Schema & Storage Model*

- **Decentralized Content-Addressed Manifest Model:** Replaces central SQL/NoSQL databases with JSON manifest documents addressed by the 256-bit DSSH root digest of the entire file.
- **Normalized Shard Entity Schema:** Tracks `shard_id` (Primary Key), numeric `stripe`, `index`, `is_parity` flag, exact `size_bytes`, and cryptographic `dssh_digest` for tamper-proof chunk verification.
- **In-Memory Kademlia Routing Table Structure:** 256 $k$-buckets ($k=8$) holding `NodeContact` structures containing 256-bit Node IDs, IP addresses, ports, and last-seen timestamps.
- **Decentralized Shard Provider Index:** In-memory map associating each cryptographic `shard_id` with a set of online provider contacts via `P2P_ANNOUNCE_SHARD`.
- **Atomic On-Disk Flat-File Persistence:** Writes incoming chunks to `.tmp` files, commits via `fsync()`, and atomically renames to `<shard_id>.chunk` to prevent corrupted states during abrupt power loss.

---

## 3. Algorithm Design

![Fig 3. Algorithmic Processing Pipeline & Recovery Control Flow](diagrams/fig3_algorithm_design.svg)
*Fig 3. Algorithmic Processing Pipeline & Recovery Control Flow*

- **From-Scratch Domain-Separated Sponge Hash (DSSH):** Implements the 24-round Keccak-f[1600] permutation ($\theta, \rho, \pi, \chi, \iota$) on a $5 \times 5 \times 64$-bit state matrix with bitrate $r = 1088$ and capacity $c = 512$ bits.
- **Cryptographic Domain Separation:** Injects 1-byte domain prefixes (`0x01` Data Shards, `0x02` Parity Shards, `0x03` Stripe Root, `0x04` Manifest Root) prior to sponge absorption, mathematically eliminating cross-type collision attacks.
- **Systematic Cauchy Reed-Solomon Codec:** Formulated over Galois Field $\text{GF}(2^8)$ with irreducible polynomial $p(x) = x^8 + x^4 + x^3 + x^2 + 1$ (`0x11D`), utilizing 512-entry logarithm/anti-logarithm tables for constant-time multiplication.
- **Cauchy Generator Matrix Invertibility:** Generator coefficients $C_{i, j} = \frac{1}{(k + i) \oplus j}$ guarantee every square submatrix is non-singular; any $k=2$ surviving shards reconstruct the stripe via Gauss-Jordan elimination.
- **Kademlia XOR Tree Routing:** Metric $d(x, y) = x \oplus y$ satisfies all metric space axioms (identity, symmetry, triangle inequality), achieving $O(\log N)$ routing convergence.
- **Autonomous Durability Recovery Flow:** Background scrubber continuously monitors peer liveness, queries missing shards, reconstructs missing shards via in-memory Reed-Solomon decoding, and re-announces providers to the DHT.

---

## 4. Security Design

![Fig 4. Security Architecture, Trust Boundaries & Defense-in-Depth](diagrams/fig4_security_design.svg)
*Fig 4. Security Architecture, Trust Boundaries & Defense-in-Depth*

- **Wire & Transport Shield:** Custom binary protocol parser verifies magic prefix `0x52464531` and validates length-prefixed buffer boundaries to prevent packet-tampering and buffer-overflow vulnerabilities.
- **Cryptographic Domain Isolation:** Strict 1-byte domain tags ensure that raw data shards and mathematical parity shards can never produce identical hashes, eliminating shard-substitution attacks.
- **Zero External Library Attack Surface:** 100% elimination of OpenSSL (`libcrypto`) removes third-party CVE risks, supply-chain vulnerabilities, and DLL hijacking vectors.
- **Content-Addressed Immutability & Anti-Bit-Rot:** Files and shards are addressed by their cryptographic digests; any silent bit-rot or on-disk tampering is detected upon transfer and immediately discarded.
- **Kademlia k-Bucket Eviction Defense:** Full buckets ping existing contacts before accepting new ones, giving preference to established nodes and mitigating Sybil and Eclipse attacks.
