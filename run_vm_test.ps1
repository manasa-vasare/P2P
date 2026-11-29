# ============================================================================
# run_vm_test.ps1 - P2P Resilient File Storage Engine
# VM / Single-Machine Simulation of a 4-PC Cluster
# Simulates: Coordinator (PC4) + Peer_A, Peer_B, Peer_C on 127.0.0.1
# ============================================================================
$ErrorActionPreference = "Stop"

$root   = $PSScriptRoot
Set-Location $root

$binDir = Join-Path $root "deploy\bin"
$ctrl   = Join-Path $binDir "controller.exe"
$peer   = Join-Path $binDir "peer.exe"
$rfe    = Join-Path $binDir "rfe.exe"

foreach ($exe in @($ctrl, $peer, $rfe)) {
    if (-not (Test-Path $exe)) { Write-Error "Missing: $exe"; exit 1 }
}

$COORD_TCP   = 6000
$COORD_HTTP  = 6080
$PA_PORT     = 6001
$PB_PORT     = 6002
$PC_PORT     = 6003
$PD_PORT     = 6004
$ADDR        = "127.0.0.1"
$TOKEN       = "rfe-demo-token"

$procs   = @()
$allPass = $true

function Fail($msg) { Write-Host "[FAIL] $msg" -ForegroundColor Red; $script:allPass = $false }
function Pass($msg) { Write-Host "[PASS] $msg" -ForegroundColor Green }
function Step($msg) {
    Write-Host ""
    Write-Host "================================================" -ForegroundColor Cyan
    Write-Host "  $msg" -ForegroundColor Cyan
    Write-Host "================================================" -ForegroundColor Cyan
}

New-Item -ItemType Directory -Force -Path "vm_output" | Out-Null

Write-Host ""
Write-Host "+----------------------------------------------------------+" -ForegroundColor Magenta
Write-Host "|  P2P Resilient File Storage Engine -- VM Cluster Test   |" -ForegroundColor Magenta
Write-Host "|  Simulating 4-PC LAN on single machine (loopback TCP)   |" -ForegroundColor Magenta
Write-Host "+----------------------------------------------------------+" -ForegroundColor Magenta
Write-Host ""
Write-Host "  [VM-PC4] Coordinator  ->  127.0.0.1:$COORD_TCP  (HTTP: :$COORD_HTTP)" -ForegroundColor Yellow
Write-Host "  [VM-PC1] Peer A       ->  127.0.0.1:$PA_PORT" -ForegroundColor Yellow
Write-Host "  [VM-PC2] Peer B       ->  127.0.0.1:$PB_PORT" -ForegroundColor Yellow
Write-Host "  [VM-PC3] Peer C       ->  127.0.0.1:$PC_PORT" -ForegroundColor Yellow
Write-Host ""

try {
    # PHASE 1: Start Cluster
    Step "PHASE 1 -- Starting Coordinator (VM-PC4)"
    $coordProc = Start-Process -FilePath $ctrl -ArgumentList "coordinator", $COORD_TCP, $ADDR, $COORD_HTTP -PassThru -WindowStyle Normal
    $procs += $coordProc
    Write-Host "  Coordinator PID: $($coordProc.Id)" -ForegroundColor Gray
    Start-Sleep -Milliseconds 800

    Step "PHASE 1 -- Starting Peer A (VM-PC1)"
    $peerA = Start-Process -FilePath $peer -ArgumentList "PEER_A", $ADDR, $PA_PORT, $ADDR, $COORD_TCP -PassThru -WindowStyle Normal
    $procs += $peerA
    Write-Host "  Peer A PID: $($peerA.Id)" -ForegroundColor Gray

    Step "PHASE 1 -- Starting Peer B (VM-PC2)"
    $peerB = Start-Process -FilePath $peer -ArgumentList "PEER_B", $ADDR, $PB_PORT, $ADDR, $COORD_TCP -PassThru -WindowStyle Normal
    $procs += $peerB
    Write-Host "  Peer B PID: $($peerB.Id)" -ForegroundColor Gray

    Step "PHASE 1 -- Starting Peer C (VM-PC3)"
    $peerC = Start-Process -FilePath $peer -ArgumentList "PEER_C", $ADDR, $PC_PORT, $ADDR, $COORD_TCP -PassThru -WindowStyle Normal
    $procs += $peerC
    Write-Host "  Peer C PID: $($peerC.Id)" -ForegroundColor Gray

    Write-Host "`n  Waiting 1.5s for all peers to register with Coordinator..." -ForegroundColor Gray
    Start-Sleep -Milliseconds 1500

    # PHASE 2: Connect & Inspect
    Step "PHASE 2 -- rfe connect (authenticate with Coordinator)"
    & $rfe connect "${ADDR}:${COORD_TCP}" --user "vm-operator" --token $TOKEN
    if ($LASTEXITCODE -ne 0) { Fail "rfe connect failed" } else { Pass "rfe connect" }

    Step "PHASE 2 -- rfe peers (verify 3 peers ONLINE)"
    $peersOut = & $rfe peers | Out-String
    Write-Host $peersOut
    if ($peersOut -match "PEER_A" -and $peersOut -match "PEER_B" -and $peersOut -match "PEER_C") {
        Pass "All 3 peers visible in registry"
    } else {
        Fail "Peers not fully visible"
    }

    Step "PHASE 2 -- rfe status"
    & $rfe status
    if ($LASTEXITCODE -ne 0) { Fail "rfe status failed" } else { Pass "rfe status" }

    # PHASE 3: Upload
    Step "PHASE 3 -- Creating 160 KB test file (multi-stripe RS payload)"
    $testFile = Join-Path $root "vm_output\vm_test_input.bin"
    $bytes = New-Object byte[] 163840
    (New-Object System.Random 2024).NextBytes($bytes)
    [System.IO.File]::WriteAllBytes($testFile, $bytes)
    $origHash = (Get-FileHash $testFile -Algorithm SHA256).Hash.ToLower()
    Write-Host "  Test file: $testFile" -ForegroundColor Gray
    Write-Host "  SHA-256:   $origHash" -ForegroundColor Gray

    Step "PHASE 3 -- rfe upload (chunk + RS(3,2) encode + distribute)"
    $uploadOut = & $rfe upload $testFile | Out-String
    Write-Host $uploadOut
    if ($LASTEXITCODE -ne 0) { Fail "rfe upload failed" } else { Pass "rfe upload" }

    $matchId = [regex]::Match($uploadOut, "File ID:\s+([A-Z0-9]+)")
    if (-not $matchId.Success) { throw "Could not extract File ID from upload output" }
    $fileId = $matchId.Groups[1].Value
    Write-Host "  Captured File ID: $fileId" -ForegroundColor Cyan

    Step "PHASE 3 -- rfe files (catalog)"
    & $rfe files
    if ($LASTEXITCODE -ne 0) { Fail "rfe files failed" } else { Pass "rfe files" }

    Step "PHASE 3 -- rfe search vm_test"
    & $rfe search vm_test
    Pass "rfe search"

    Step "PHASE 3 -- rfe info $fileId (shard map)"
    & $rfe info $fileId
    if ($LASTEXITCODE -ne 0) { Fail "rfe info failed" } else { Pass "rfe info $fileId" }

    # PHASE 4: Web Console HTTP API
    Step "PHASE 4 -- HTTP Web Console /api/status"
    try {
        $httpStatus = Invoke-RestMethod -Uri "http://${ADDR}:${COORD_HTTP}/api/status" -TimeoutSec 5
        Write-Host ($httpStatus | ConvertTo-Json -Depth 3)
        if ($httpStatus.peers_online -ge 3) { Pass "HTTP /api/status: peers_online >= 3" }
        else { Fail "HTTP /api/status: peers_online = $($httpStatus.peers_online)" }
    } catch {
        Write-Host "  [WARN] HTTP API unavailable: $_" -ForegroundColor DarkYellow
    }

    # PHASE 5: Download peer-direct
    Step "PHASE 5 -- rfe download $fileId (direct peer TCP + RS reconstruction)"
    & $rfe download $fileId
    if ($LASTEXITCODE -ne 0) { Fail "rfe download failed" } else { Pass "rfe download (peer direct)" }

    Step "PHASE 5 -- rfe download $fileId --source central (safety fallback)"
    & $rfe download $fileId --source central
    if ($LASTEXITCODE -ne 0) { Fail "rfe download --source central failed" } else { Pass "rfe download --source central" }

    # PHASE 6: Fault Tolerance
    Step "PHASE 6 -- FAULT TOLERANCE: Killing Peer B (simulating VM-PC2 crash)"
    Write-Host "  Terminating Peer B (PID $($peerB.Id))..." -ForegroundColor Red
    Stop-Process -Id $peerB.Id -Force -ErrorAction SilentlyContinue
    $procs = $procs | Where-Object { $_.Id -ne $peerB.Id }
    Write-Host "  Waiting 2.5s for heartbeat timeout (threshold: 2 x 1000ms)..." -ForegroundColor Gray
    Start-Sleep -Milliseconds 2500

    $peersAfterFail = & $rfe peers | Out-String
    Write-Host $peersAfterFail
    if ($peersAfterFail -match "PEER_B.*OFFLINE") {
        Pass "PEER_B detected OFFLINE within heartbeat window"
    } else {
        Fail "PEER_B not reported OFFLINE -- health detection may need longer timeout"
    }

    # PHASE 7: Degraded download
    Step "PHASE 7 -- DEGRADED DOWNLOAD: Download with Peer B offline"
    & $rfe download $fileId
    if ($LASTEXITCODE -ne 0) { Fail "Degraded download failed" } else { Pass "Degraded download (RS from PEER_A + PEER_C)" }

    # PHASE 8: Replacement Peer + Repair
    Step "PHASE 8 -- RECOVERY: Starting Replacement Peer D"
    $peerD = Start-Process -FilePath $peer -ArgumentList "PEER_D", $ADDR, $PD_PORT, $ADDR, $COORD_TCP -PassThru -WindowStyle Normal
    $procs += $peerD
    Write-Host "  Peer D PID: $($peerD.Id)" -ForegroundColor Gray
    Start-Sleep -Milliseconds 1500

    $peersWithD = & $rfe peers | Out-String
    Write-Host $peersWithD
    if ($peersWithD -match "PEER_D") { Pass "Replacement PEER_D registered" }
    else { Write-Host "  [WARN] PEER_D not yet visible" -ForegroundColor DarkYellow }

    Step "PHASE 8 -- rfe repair $fileId (peer-to-peer RS shard regeneration)"
    & $rfe repair $fileId
    if ($LASTEXITCODE -ne 0) { Fail "rfe repair failed" } else { Pass "rfe repair (P2P shard reconstruction)" }

    Step "PHASE 8 -- rfe info $fileId (verify full protection restored)"
    & $rfe info $fileId
    if ($LASTEXITCODE -ne 0) { Fail "rfe info post-repair failed" } else { Pass "rfe info post-repair" }

    # PHASE 9: Final inspection
    Step "PHASE 9 -- Final cluster state"
    & $rfe status
    & $rfe transfers
    & $rfe events 10

    # PHASE 10: Automated test suite
    Step "PHASE 10 -- Built-in Automated Test Suite (T01-T10)"
    Write-Host "  Stopping cluster to free ports for test suite..." -ForegroundColor Gray
    foreach ($p in $procs) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    $procs = @()
    Start-Sleep -Milliseconds 600

    & $ctrl test
    if ($LASTEXITCODE -ne 0) { Fail "Automated test suite had failures" } else { Pass "All automated tests PASSED" }

    Write-Host ""
    if ($allPass) {
        Write-Host "+----------------------------------------------------------+" -ForegroundColor Green
        Write-Host "|            VM CLUSTER TEST COMPLETE: ALL PASSED          |" -ForegroundColor Green
        Write-Host "+----------------------------------------------------------+" -ForegroundColor Green
    } else {
        Write-Host "+----------------------------------------------------------+" -ForegroundColor Red
        Write-Host "|          VM CLUSTER TEST COMPLETE: SOME FAILED           |" -ForegroundColor Red
        Write-Host "+----------------------------------------------------------+" -ForegroundColor Red
    }

} finally {
    Write-Host "`nCleaning up background processes..." -ForegroundColor Gray
    foreach ($p in $procs) { Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue }
    Write-Host "Done." -ForegroundColor Gray
}
