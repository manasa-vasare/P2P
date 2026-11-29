# How to Run: Pure P2P Resilient File Storage Engine
### *Complete Step-by-Step Execution Guide (Windows 11, Ubuntu VM, Kali Linux VM)*

---

## 1. Project Directory Location

The active project root directory is located at:
```text
C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Enginee\P2P-Resilient-File-Storage-Engine
```

---

## 2. Quick-Start (Method A: 1-Click Launchers — Easiest)

We have created automated 1-click launchers so you do not need to memorize or type long IP addresses or port flags.

### On Windows 11 Host:
1. Open Windows File Explorer and navigate to:
   `C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Enginee\P2P-Resilient-File-Storage-Engine`
2. **Double-click:**
   `START_WINDOWS_NODE.bat`
3. **What happens automatically:**
   * Detects local IP address.
   * Starts the P2P daemon on port `7001` (binding to `0.0.0.0`).
   * Opens the Web Dashboard automatically in your default browser at:
     👉 **`http://localhost:8081`**

### On Ubuntu Linux VM:
1. Open the Terminal in Ubuntu and navigate to the project directory:
   ```bash
   cd ~/Desktop/P2P-Resilient-File-Storage-Engine
   ```
2. Run the 1-click launcher:
   ```bash
   bash START_LINUX_NODE.sh
   ```
3. **What happens automatically:**
   * Detects Ubuntu's VM IP address.
   * Compiles the binary if missing.
   * Automatically bootstraps to the Windows Node (`192.168.80.1:7001`).
   * Opens the Ubuntu Web Dashboard at **`http://localhost:8082`**.

### On Kali Linux VM:
1. Open the Terminal in Kali and navigate to the project directory:
   ```bash
   cd ~/Desktop/P2P-Resilient-File-Storage-Engine
   ```
2. Start the Kali peer:
   ```bash
   ./bin/p2p_node --daemon --port 7003 --bind 0.0.0.0 --announce-ip 192.168.80.134 --bootstrap 192.168.80.1:7001 --web-port 8083
   ```

---

## 3. Manual Terminal Commands (Method B: Command-Line Control)

If you prefer launching nodes or uploading/downloading from PowerShell or bash terminals, use these exact commands:

### A. Start Node 1 (Windows Host)
Open PowerShell:
```powershell
cd C:\Users\manas\Downloads\P2P-Resilient-File-Storage-Enginee\P2P-Resilient-File-Storage-Engine
.\bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip 192.168.80.1 --web-port 8081
```

### B. Start Node 2 (Ubuntu VM)
Open Ubuntu Terminal:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7002 --bind 0.0.0.0 --announce-ip 192.168.80.133 --bootstrap 192.168.80.1:7001 --web-port 8082
```

### C. Start Node 3 (Kali Linux VM)
Open Kali Terminal:
```bash
cd ~/Desktop/P2P-Resilient-File-Storage-Engine
./bin/p2p_node --daemon --port 7003 --bind 0.0.0.0 --announce-ip 192.168.80.134 --bootstrap 192.168.80.1:7001 --web-port 8083
```

---

## 4. File Operations: Upload & Download

### Option 1: Via Web Dashboard (Recommended for Presentations)
1. Open your browser on Windows:
   👉 **`http://localhost:8081`**
2. **To Upload:**
   * Drag and drop any file (e.g. `test_sample.txt` or a PDF) onto the **Upload Zone**.
   * Watch the live event log show **Smart-DACA chunking**, **Cauchy Reed-Solomon parity generation**, and **DHT shard dispersal**!
3. **To Download:**
   * Look at the **Distributed Content Drive** table at the bottom.
   * Click **Download** next to any file. The engine fetches shards from peers, reconstructs in RAM, and saves the verified file to your browser downloads.

### Option 2: Via CLI
In a separate PowerShell window:
* **Publish a File:**
  ```powershell
  .\bin\p2p_node.exe publish test_sample.txt --bootstrap 127.0.0.1:7001
  ```
* **Download & Reconstruct a File:**
  ```powershell
  .\bin\p2p_node.exe download <ROOT_SHA256_HASH> restored_file.txt --bootstrap 127.0.0.1:7001
  ```

---

## 5. Live Fault-Tolerance Demonstration (The "Kill Test")

To prove self-healing and Cauchy Reed-Solomon resilience to your professor:

1. **Verify Healthy State:** Ensure all 3 nodes (Windows, Ubuntu, Kali) are running and the dashboard shows **`3/3 Online`**.
2. **Publish a File:** Upload a file through the Windows dashboard (`http://localhost:8081`).
3. **Verify Shard Storage on Linux:**
   In Ubuntu terminal, check:
   ```bash
   ls -la data/node_7002/shards/
   ```
   Confirm shards are stored on the Linux filesystem.
4. **Simulate a Hard Crash:**
   In Ubuntu terminal, press **`Ctrl + C`** to kill Node 2 (or pause the VM in VMware).
   The Windows dashboard will update to show degraded redundancy.
5. **Download from Windows:**
   Click **Download** on Windows (or run the CLI download command).
6. **The Result:**
   Watch the terminal output prove:
   * **Missing Shard Detected:** Node 2 is unreachable.
   * **Cauchy Reed-Solomon In-Memory Decoder:** Solves Galois Field linear equations in RAM.
   * **Outcome:** **`[100% BIT-PERFECT MATCH CONFIRMED]`**! The file downloads completely intact despite the dead node!

---

## 6. Accessing All Web Dashboards

| Node | Physical / VM Environment | Dashboard URL |
| :--- | :--- | :--- |
| **Node 1** | Windows 11 Host | `http://localhost:8081` |
| **Node 2** | Ubuntu Linux VM | `http://192.168.80.133:8082` *(or `localhost:8082` inside VM)* |
| **Node 3** | Kali Linux VM | `http://192.168.80.134:8083` *(or `localhost:8083` inside VM)* |
