# ============================================================================
# run_demo.ps1 - Pure P2P Cluster Live Demo Launcher (Windows)
#
# Spawns a fully decentralized, serverless P2P mesh cluster using Kademlia DHT,
# Systematic Reed-Solomon RS(3,2) erasure coding, and autonomous repair.
# ZERO central coordinator involved.
# ============================================================================
param(
    [int]$BasePort = 7001,
    [int]$Peers = 3,
    [switch]$Interactive,
    [switch]$NoBrowser
)

$ErrorActionPreference = "Stop"
$root = $PSScriptRoot
Set-Location $root

$nodeExe = Join-Path $root "bin\p2p_node.exe"
if (-not (Test-Path $nodeExe)) {
    Write-Host "[!] p2p_node.exe not found in bin\. Building now..." -ForegroundColor Yellow
    & ".\build_p2p.ps1"
}

if (-not (Test-Path $nodeExe)) {
    Write-Error "Failed to build or find bin\p2p_node.exe"
    exit 1
}

Write-Host "==================================================================" -ForegroundColor Cyan
Write-Host "  PURE P2P RESILIENT DISTRIBUTED FILE STORAGE & RECOVERY ENGINE   " -ForegroundColor Cyan
Write-Host "  100% Serverless Mesh - Zero Single Point of Failure (C++17)     " -ForegroundColor Cyan
Write-Host "==================================================================" -ForegroundColor Cyan

$procs = @()
try {
    # 1. Start Bootstrap Node (Node 1)
    $bPort = $BasePort
    $bStorage = "data/node_$bPort"
    if (Test-Path $bStorage) { Remove-Item -Recurse -Force $bStorage -ErrorAction SilentlyContinue }
    
    Write-Host "[1/3] Spawning Bootstrap Node 1 on port $bPort..." -ForegroundColor Green
    $p1 = Start-Process -FilePath $nodeExe `
        -ArgumentList "--port $bPort --storage $bStorage --daemon" `
        -WorkingDirectory $root -PassThru
    $procs += $p1
    Start-Sleep -Milliseconds 700

    # 2. Start Peer Nodes bootstrapping from Node 1
    for ($i = 1; $i -lt $Peers; $i++) {
        $pPort = $BasePort + $i
        $pStorage = "data/node_$pPort"
        if (Test-Path $pStorage) { Remove-Item -Recurse -Force $pStorage -ErrorAction SilentlyContinue }

        Write-Host "[2/3] Spawning Node $($i + 1) on port $pPort (bootstrapping from :$bPort)..." -ForegroundColor Green
        $p = Start-Process -FilePath $nodeExe `
            -ArgumentList "--port $pPort --storage $pStorage --bootstrap 127.0.0.1:$bPort --daemon" `
            -WorkingDirectory $root -PassThru
        $procs += $p
        Start-Sleep -Milliseconds 600
    }

    Write-Host "`n[SUCCESS] Pure P2P Cluster is ACTIVE with $Peers symmetric nodes!" -ForegroundColor Cyan
    Write-Host "No central coordinator exists. Every node acts as router, storage provider, and client." -ForegroundColor DarkGray
    
    # 3. Publish sample file to demonstrate end-to-end functionality
    Write-Host "`n--- Demonstrating Live P2P Publishing ---" -ForegroundColor Yellow
    $sampleFile = "test_sample.txt"
    if (-not (Test-Path $sampleFile)) {
        "Pure P2P Resilient File Storage Engine Live Verification Data Payload." * 500 | Out-File -FilePath $sampleFile -Encoding utf8
    }
    $fileHash = (Get-FileHash $sampleFile -Algorithm SHA256).Hash.ToLower()
    Write-Host "Publishing '$sampleFile' (SHA-256: $fileHash) via Node 1..." -ForegroundColor White

    $pubOut = & $nodeExe --bootstrap "127.0.0.1:$bPort" publish $sampleFile
    Write-Host $pubOut -ForegroundColor Gray
    Start-Sleep -Milliseconds 1200

    Write-Host "`n--- Live Shard Dispersion Across Mesh ---" -ForegroundColor Yellow
    for ($i = 0; $i -lt $Peers; $i++) {
        $port = $BasePort + $i
        $sDir = "data/node_$port/shards"
        $count = (Get-ChildItem -Path $sDir -ErrorAction SilentlyContinue | Measure-Object).Count
        Write-Host "  * Node $($i + 1) (: $port): $count Reed-Solomon shards stored" -ForegroundColor White
    }

    if (-not $NoBrowser) {
        Write-Host "`nOpening Visual Dashboard in default browser..." -ForegroundColor Green
        Start-Process "$root\web\index.html"
    }

    Write-Host "`n--- How to Interact with the Running P2P Network ---" -ForegroundColor Cyan
    Write-Host "Open any terminal and run:" -ForegroundColor White
    Write-Host "  .\bin\p2p_node.exe --bootstrap 127.0.0.1:$bPort download $fileHash restored.txt" -ForegroundColor Yellow
    Write-Host "  .\bin\p2p_node.exe --port 8000 --bootstrap 127.0.0.1:$bPort" -ForegroundColor Yellow
    Write-Host "`nPress [ENTER] to stop all cluster nodes cleanly..." -ForegroundColor Magenta
    [void](Read-Host)
}
finally {
    Write-Host "`nStopping all Pure P2P cluster nodes..." -ForegroundColor Yellow
    foreach ($p in $procs) {
        if ($p -and -not $p.HasExited) {
            Stop-Process -Id $p.Id -Force -ErrorAction SilentlyContinue
        }
    }
    Get-Process -Name "p2p_node" -ErrorAction SilentlyContinue | Stop-Process -Force
    Write-Host "All nodes stopped cleanly." -ForegroundColor Green
}
