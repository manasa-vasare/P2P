# ============================================================================
# build_p2p.ps1 - Compile the Pure P2P Engine with g++ (MSYS2 / MinGW-w64)
# ============================================================================
$ErrorActionPreference = "Stop"

Write-Host "Compiling Pure P2P Resilient File Storage & Recovery Node..." -ForegroundColor Cyan

$sources = @(
    "engine/coding/gf256.cpp",
    "engine/coding/reed_solomon.cpp",
    "engine/coding/adaptive_chunker.cpp",
    "engine/chunking/chunk_manager.cpp",
    "engine/communication/protocol.cpp",
    "engine/communication/tcp_client.cpp",
    "engine/communication/tcp_server.cpp",
    "engine/dht/dht_id.cpp",
    "engine/dht/routing_table.cpp",
    "engine/p2p/p2p_node.cpp",
    "engine/web/p2p_http_server.cpp",
    "p2p/main.cpp"
)

$outDir = "bin"
if (!(Test-Path $outDir)) {
    New-Item -ItemType Directory -Path $outDir | Out-Null
}

$outputExe = "$outDir/p2p_node.exe"

$cmd = "g++ -std=c++17 -O2 -I. -I third_party $($sources -join ' ') -lcrypto -lws2_32 -lbcrypt -o $outputExe"
Write-Host "Executing: $cmd" -ForegroundColor Gray
Invoke-Expression $cmd

if (Test-Path $outputExe) {
    Write-Host "[SUCCESS] Pure P2P Node binary built successfully at: $outputExe" -ForegroundColor Green
} else {
    Write-Host "[ERROR] Build failed to generate $outputExe" -ForegroundColor Red
    exit 1
}
