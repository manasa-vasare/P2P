# ============================================================================
# test_pure_p2p.ps1 - Automated End-to-End Verification for Pure P2P Engine
#
# Scenario:
# 1. Launches 3 Pure P2P nodes (Port 7001, 7002, 7003)
# 2. Publishes a file on Node 1 (encodes with RS(3,2), distributes to DHT)
# 3. Kills Node 2 (simulating peer failure / network drop)
# 4. Downloads & reconstructs file on Node 3 (RS recovery with dead peer)
# 5. Verifies 100% byte & SHA-256 identity
# ============================================================================
$ErrorActionPreference = "Stop"

$baseDir = $PSScriptRoot
Set-Location $baseDir

Write-Host "=================================================================" -ForegroundColor Cyan
Write-Host "       STARTING PURE P2P RESILIENT ENGINE TEST SUITE             " -ForegroundColor Cyan
Write-Host "=================================================================" -ForegroundColor Cyan

# Cleanup old test storage
if (Test-Path "data/test_node_7001") { Remove-Item -Recurse -Force "data/test_node_7001" }
if (Test-Path "data/test_node_7002") { Remove-Item -Recurse -Force "data/test_node_7002" }
if (Test-Path "data/test_node_7003") { Remove-Item -Recurse -Force "data/test_node_7003" }
if (Test-Path "test_sample.txt")    { Remove-Item -Force "test_sample.txt" }
if (Test-Path "downloaded.txt")     { Remove-Item -Force "downloaded.txt" }

# Create test payload (150 KB random / text data spanning multiple stripes)
$content = "Resilient Pure Peer-to-Peer Storage Engine Verification Payload.`n" * 2500
[System.IO.File]::WriteAllText("$baseDir\test_sample.txt", $content)
$origHash = (Get-FileHash "$baseDir\test_sample.txt" -Algorithm SHA256).Hash.ToLower()
Write-Host "[1] Generated Test Payload (Size: $([System.IO.File]::ReadAllBytes("$baseDir\test_sample.txt").Length) bytes, SHA-256: $origHash)" -ForegroundColor Green

# 1. Start Node 1 (Bootstrap node)
Write-Host "[2] Spawning Node 1 on port 7001..." -ForegroundColor Yellow
$p1 = Start-Process -FilePath "bin\p2p_node.exe" -ArgumentList "--port 7001 --storage data/test_node_7001 --daemon" -PassThru
Start-Sleep -Milliseconds 800

# 2. Start Node 2 (Bootstrapping from Node 1)
Write-Host "[3] Spawning Node 2 on port 7002 (bootstrapping from :7001)..." -ForegroundColor Yellow
$p2 = Start-Process -FilePath "bin\p2p_node.exe" -ArgumentList "--port 7002 --storage data/test_node_7002 --bootstrap 127.0.0.1:7001 --daemon" -PassThru
Start-Sleep -Milliseconds 800

# 3. Start Node 3 (Bootstrapping from Node 1)
Write-Host "[4] Spawning Node 3 on port 7003 (bootstrapping from :7001)..." -ForegroundColor Yellow
$p3 = Start-Process -FilePath "bin\p2p_node.exe" -ArgumentList "--port 7003 --storage data/test_node_7003 --bootstrap 127.0.0.1:7001 --daemon" -PassThru
Start-Sleep -Milliseconds 1200

try {
    # 4. Publish file via Node 1
    Write-Host "[5] Publishing file to P2P network through Node 1..." -ForegroundColor Yellow
    $pubOutput = & "bin\p2p_node.exe" --bootstrap 127.0.0.1:7001 publish "$baseDir\test_sample.txt"
    Write-Host $pubOutput -ForegroundColor Gray

    # Give DHT time to propagate shard announcements
    Start-Sleep -Milliseconds 1500

    # 5. Check shard distribution
    $shards1 = Get-ChildItem -Path "data/test_node_7001/shards" -ErrorAction SilentlyContinue | Measure-Object | Select-Object -ExpandProperty Count
    $shards2 = Get-ChildItem -Path "data/test_node_7002/shards" -ErrorAction SilentlyContinue | Measure-Object | Select-Object -ExpandProperty Count
    $shards3 = Get-ChildItem -Path "data/test_node_7003/shards" -ErrorAction SilentlyContinue | Measure-Object | Select-Object -ExpandProperty Count

    Write-Host "[6] Shards Stored Across P2P Nodes:" -ForegroundColor Cyan
    Write-Host "    - Node 1 (:7001): $shards1 shards" -ForegroundColor White
    Write-Host "    - Node 2 (:7002): $shards2 shards" -ForegroundColor White
    Write-Host "    - Node 3 (:7003): $shards3 shards" -ForegroundColor White

    # 6. Simulate Peer Failure: KILL Node 2!
    Write-Host "[7] SIMULATING PEER FAILURE: Terminating Node 2 (PID $($p2.Id))..." -ForegroundColor Red
    Stop-Process -Id $p2.Id -Force
    Start-Sleep -Milliseconds 1000
    Write-Host "    Node 2 is DEAD. Shards on Node 2 are now inaccessible!" -ForegroundColor Red

    # 7. Download & Reconstruct through Node 3
    Write-Host "[8] Attempting P2P download & Reed-Solomon reconstruction via Node 3..." -ForegroundColor Yellow
    $dlOutput = & "bin\p2p_node.exe" --bootstrap 127.0.0.1:7003 download $origHash "$baseDir\downloaded.txt"
    Write-Host $dlOutput -ForegroundColor Gray

    if (!(Test-Path "$baseDir\downloaded.txt")) {
        Write-Host "[FAIL] Downloaded file was not produced!" -ForegroundColor Red
        exit 1
    }

    $dlHash = (Get-FileHash "$baseDir\downloaded.txt" -Algorithm SHA256).Hash.ToLower()
    Write-Host "[9] Reconstructed File SHA-256: $dlHash" -ForegroundColor Cyan

    if ($dlHash -eq $origHash) {
        Write-Host "=================================================================" -ForegroundColor Green
        Write-Host "  TEST PASSED: 100% BIT-PERFECT RECONSTRUCTION ACHIEVED!         " -ForegroundColor Green
        Write-Host "  Reed-Solomon successfully restored data despite dead peer!     " -ForegroundColor Green
        Write-Host "  ZERO central coordinator involved - Pure Peer-to-Peer Engine!  " -ForegroundColor Green
        Write-Host "=================================================================" -ForegroundColor Green
    } else {
        Write-Host "[FAIL] Hash mismatch! Expected $origHash, Got $dlHash" -ForegroundColor Red
        exit 1
    }

} finally {
    Write-Host "[10] Cleaning up test processes..." -ForegroundColor Gray
    Get-Process -Id $p1.Id, $p3.Id -ErrorAction SilentlyContinue | Stop-Process -Force
    Get-Process -Name "p2p_node" -ErrorAction SilentlyContinue | Stop-Process -Force
}
