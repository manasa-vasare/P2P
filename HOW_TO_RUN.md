# 📖 Complete Foolproof Guide: How to Run the P2P Resilient Storage Engine
**Pure Peer-to-Peer Distributed Storage Swarm (C++17) with Cauchy Reed-Solomon RS(3,2) & Kademlia DHT**

---

## ⚡ 30-Second Quick-Start Cheat Sheet

| Machine | Method 1: 1-Click GUI (Easiest) | Method 2: Command-Line (Terminal) | Dashboard URL |
| :--- | :--- | :--- | :--- |
| **Node 1 (Windows Host)** | Double-click `START_WINDOWS_NODE.bat` | `.\bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip 192.168.80.1 --web-port 8081` | `http://localhost:8081` |
| **Node 2 (Ubuntu VM)** | Run: `bash START_LINUX_NODE.sh` | `./bin/p2p_node --daemon --port 7002 --bind 0.0.0.0 --announce-ip 192.168.80.133 --bootstrap 192.168.80.1:7001 --web-port 8082` | `http://localhost:8082` |
| **Node 3 (Kali VM)** | Run: `bash START_LINUX_NODE.sh 192.168.80.1 7001 7003 8083` | `./bin/p2p_node --daemon --port 7003 --bind 0.0.0.0 --announce-ip 192.168.80.134 --bootstrap 192.168.80.1:7001 --web-port 8083` | `http://localhost:8083` |
| **Node 4 (Late 4th VM)** | Run: `bash START_LINUX_NODE.sh 192.168.80.1 7001 7004 8084` | `./bin/p2p_node --daemon --port 7004 --bind 0.0.0.0 --announce-ip 192.168.80.135 --bootstrap 192.168.80.1:7001 --web-port 8084` | `http://localhost:8084` |

---

## 📌 Table of Contents
1. [Pre-Flight Checklist (Do this 2 minutes before running)](#1-pre-flight-checklist)
2. [Method 1: 1-Click Launchers (Zero Typing Needed)](#2-method-1-1-click-launchers-recommended-for-ease)
3. [Method 2: Command-Line Control (PowerShell & Linux Terminal)](#3-method-2-command-line-control-exact-terminal-commands)
4. [Step-by-Step Live Demo (Upload, Inspect Shards & The "Kill Test")](#4-step-by-step-live-demo-walkthrough)
5. [The 4th VM Workflow: Requesting Files on a Late-Joining Node](#5-the-4th-vm-workflow-late-joining-node-requests-file)
6. [How to Find Your IP Address (If your IPs are different)](#6-how-to-find-your-ip-address)
7. [Running with 4 Physical Laptops on Wi-Fi](#7-running-with-4-physical-laptops-on-wi-fi)
8. [Single-Machine Simulation (1 Laptop, No VMs)](#8-single-machine-simulation-1-laptop-no-vms)
9. [Troubleshooting Guide (What if something goes wrong?)](#9-troubleshooting-guide)

---

## 1. Pre-Flight Checklist

Before launching nodes for a presentation or evaluation, do these **two quick steps on Windows**:

### Step A: Allow Windows Firewall (Run Once)
Windows Firewall might block incoming connections from Linux VMs.
* Right-click `ALLOW_FIREWALL.bat` and select **"Run as Administrator"**.
* *(Or open PowerShell as Admin and run: `New-NetFirewallRule -DisplayName "P2P" -LocalPort 7001-7005,8081-8085 -Protocol TCP -Action Allow`)*

### Step B: Reset to Clean State
To ensure your demo starts fresh with **0 files** and no old test caches:
* Double-click `PREPARE_DEMO.bat`.
* This safely clears old test chunks and leaves you with a brand new cluster.

---

## 2. Method 1: 1-Click Launchers (Recommended for Ease)

You do not need to memorize terminal commands or IP flags. We have provided automated launchers.

### On Node 1 (Windows 11 Host):
1. Open the project folder:
   `C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Engine`
2. **Double-click:** `START_WINDOWS_NODE.bat`
3. **What happens automatically:**
   * Detects the host IP address (`192.168.80.1`).
   * Starts the P2P engine on port `7001`.
   * Opens your browser automatically to **`http://localhost:8081`**.
   * Leave this black console window open!

---

### On Node 2 (Ubuntu Linux VM):
1. Open the Terminal in Ubuntu (`Ctrl + Alt + T`).
2. Go to the project directory:
   ```bash
   cd ~/Desktop/P2P-Resilient-File-Storage-Engine
   ```
3. Run the automated script:
   ```bash
   bash START_LINUX_NODE.sh
   ```
4. **What happens automatically:**
   * Checks if the C++ binary is compiled (compiles automatically if missing).
   * Connects to Windows Node 1 at `192.168.80.1:7001`.
   * Opens the Ubuntu browser at **`http://localhost:8082`**.
   * Both Windows and Ubuntu dashboards now show **`2 / 2 Nodes Online`**!

---

### On Node 3 (Kali Linux VM):
1. Open Terminal in Kali.
2. Go to the project directory:
   ```bash
   cd ~/Desktop/P2P-Resilient-File-Storage-Engine
   ```
3. Run with port arguments:
   ```bash
   bash START_LINUX_NODE.sh 192.168.80.1 7001 7003 8083
   ```
4. **What happens automatically:**
   * Starts on port `7003` with web dashboard on `8083`.
   * Connects to Windows Node 1.
   * All three dashboards now show **`3 / 3 Nodes Online`**!

---

## 3. Method 2: Command-Line Control (Exact Terminal Commands)

If you prefer copying and pasting exact commands into terminals, use these:

### Node 1 — Windows Host
Open **PowerShell**:
```powershell
cd C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Engine
.\bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip 192.168.80.1 --web-port 8081
```
*Open `http://localhost:8081` in your browser.*

---

### Node 2 — Ubuntu Linux VM
Open **Ubuntu Terminal**:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7002 --bind 0.0.0.0 --announce-ip 192.168.80.133 --bootstrap 192.168.80.1:7001 --web-port 8082
```
*Open `http://localhost:8082` in Ubuntu browser.*

---

### Node 3 — Kali Linux VM
Open **Kali Terminal**:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7003 --bind 0.0.0.0 --announce-ip 192.168.80.134 --bootstrap 192.168.80.1:7001 --web-port 8083
```
*Open `http://localhost:8083` in Kali browser.*

---

## 4. Step-by-Step Live Demo Walkthrough

Once your 3 nodes are running, follow this sequence to show the core features:

```
[Windows Host: Node 1] ───(TCP)─── [Ubuntu VM: Node 2]
         │                                │
       (TCP)                            (TCP)
         │                                │
         └────────── [Kali VM: Node 3] ───┘
```

### Action 1: Verify the Swarm is Connected
Look at the top of the Web Dashboard on Windows (`http://localhost:8081`):
* The peer counter should read: **`3 / 3 Nodes Online`**.
* The peer cards below show the other machines with green **ONLINE** status dots.

### Action 2: Ingest & Disperse a File (Upload)
1. In the Windows Dashboard, find the **Upload Zone** (dashed box).
2. Drag and drop any file (e.g. `test_sample.txt`, an image, or a PDF).
3. The upload completes in milliseconds!
4. **What just happened under the hood:**
   * **SHA-256 Hashing:** Generates the unique Content Identifier (CID).
   * **Smart-DACA Chunking:** Determines optimal shard size.
   * **Cauchy Reed-Solomon RS(3,2):** Generates $K=2$ Data Shards (`D0`, `D1`) and $M=1$ Cauchy Parity Shard (`P0`).
   * **Dispersal:** 
     * `Shard D0` is stored locally on Windows.
     * `Shard D1` is sent over TCP to Ubuntu VM.
     * `Shard P0` is sent over TCP to Kali VM.
5. Click **Inspect** next to the file:
   * View the **Shard Matrix** showing the physical IP address where each shard is stored!

---

## 5. The 4th VM Workflow: Late-Joining Node Requests File

This answers: *"Can a 4th node that wasn't there during upload come in and download the file?"*

**Yes!** Here is how to show it:

### 1. Start VM 4 (Late Peer)
Open terminal in the 4th VM:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7004 --bind 0.0.0.0 --announce-ip 192.168.80.135 --bootstrap 192.168.80.1:7001 --web-port 8084
```

### 2. What Happens Automatically
* VM 4 connects to the cluster and learns about all nodes &rarr; status updates to **`4 / 4 Nodes Online`**.
* Open **`http://localhost:8084`** on VM 4.
* In the **Distributed Content Drive** table, the uploaded file **is already visible** via DHT metadata sync!

### 3. Request & Download the File on VM 4
* **Via Web:** Click the **Download** button next to the file.
* **Via Terminal CLI:**
  ```bash
  ./bin/p2p_node download <ROOT_SHA256_HASH> downloaded_file.txt --bootstrap 192.168.80.1:7001
  ```
* **Result:** VM 4 contacts Windows (`D0`), Ubuntu (`D1`), and Kali (`P0`), downloads the pieces, verifies SHA-256 integrity, and saves the complete, identical file!

---

### 💥 The "Kill Test" (Live Fault-Tolerance Demo)
To prove resilience to your professor:
1. Walk over to **Ubuntu (Node 2)** and press **`Ctrl + C`** in the terminal to kill it.
2. Dashboards will update to show Ubuntu is **OFFLINE** and redundancy is degraded.
3. On **VM 4**, click **Download** again:
   * VM 4 detects Ubuntu is DEAD and Shard `D1` cannot be reached.
   * VM 4 grabs surviving `D0` from Windows and `P0` from Kali.
   * The in-memory **Cauchy Reed-Solomon Decoder** solves Galois Field linear equations in RAM:
     $$D_1 = c_1^{-1} \cdot (P_0 \oplus c_0 \cdot D_0) \pmod{GF(2^8)}$$
   * **Outcome:** **`[100% BIT-PERFECT MATCH CONFIRMED]`**! The file downloads completely intact with **zero loss** despite a dead node!

---

## 6. How to Find Your IP Address

If your VMware network uses different IPs than `192.168.80.x`:

### On Windows:
1. Open PowerShell and run:
   ```powershell
   ipconfig
   ```
2. Look for **`Ethernet adapter VMware Network Adapter VMnet8`**:
   * The **IPv4 Address** (e.g. `192.168.80.1`) is your Windows Host IP.

### On Linux (Ubuntu / Kali):
1. Open Terminal and run:
   ```bash
   hostname -I
   ```
2. The first IP printed (e.g. `192.168.80.133`) is that VM's IP address.

---

## 7. Running with 4 Physical Laptops on Wi-Fi

If you are using 4 separate laptops connected to the same Wi-Fi router or phone hotspot:

1. **Connect all 4 laptops to the same Wi-Fi / Hotspot.**
2. **Laptop 1:** Double-click `START_NODE.bat`.  
   *(It automatically detects your Wi-Fi IP and broadcasts discovery beacons).*
3. **Laptop 2, 3, and 4:** Double-click `START_NODE.bat` on each laptop.
4. **Zero-Config Result:** Within 2 seconds, all laptops discover each other via UDP beacons on port `7099`—no one has to type any IP address!
5. Open `http://localhost:8081` on each laptop.

---

## 8. Single-Machine Simulation (1 Laptop, No VMs)

If you don't have VMs open and want to run an automated simulation on your Windows laptop:

1. Open PowerShell in the project directory:
   ```powershell
   .\test_pure_p2p.ps1
   ```
2. **What this automated script executes:**
   * Starts Node 1 (`:7001`), Node 2 (`:7002`), and Node 3 (`:7003`) on `127.0.0.1`.
   * Ingests a 150 KB test payload via Node 1 with Cauchy RS(3,2).
   * **Kills Node 2** process (simulates peer failure).
   * Downloads and reconstructs the file on Node 3.
   * Compares SHA-256 hashes byte-for-byte and prints **`ALL TESTS PASSED`**.

---

## 9. Troubleshooting Guide

#### Problem 1: "Bootstrap peer unreachable" warning in terminal
* **What it means:** The node couldn't reach the bootstrap IP/port at that exact moment.
* **Solution:** Don't panic! The node automatically re-pings the bootstrap node every **3 seconds** in the background. As soon as you start Node 1, it will connect automatically without needing a restart.
* Also check Windows Firewall: run `ALLOW_FIREWALL.bat` as Administrator.

#### Problem 2: Linux terminal says `./bin/p2p_node: No such file or directory`
* **Solution:** The C++ binary hasn't been compiled on that Linux VM yet. Run:
  ```bash
  bash deploy_linux/build.sh
  ```
  This installs build tools if missing and builds `bin/p2p_node` in ~5 seconds.

#### Problem 3: Linux VM cannot ping Windows Host (`192.168.80.1`)
* **Solution:** In VMware Workstation:
  * Select your VM &rarr; **Settings** &rarr; **Network Adapter**.
  * Ensure it is set to **NAT** (not Host-Only).
  * Go to VMware menu: **Edit** &rarr; **Virtual Network Editor** &rarr; verify `VMnet8 (NAT)` is enabled.

#### Problem 4: `libcrypto-3-x64.dll` missing error on Windows
* **Solution:** Double-click `START_WINDOWS_NODE.bat` or `START_NODE.bat`—both scripts automatically copy the required OpenSSL DLL into `bin/` if it is missing.

#### Problem 5: How to reset everything to clean state
* **Solution:** 
  * On Windows: Run `PREPARE_DEMO.bat`.
  * On Linux: Run `rm -rf data/node_*`.
