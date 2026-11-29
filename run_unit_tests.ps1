# ============================================================================
# run_unit_tests.ps1 - Compile and Run Acceptance Criteria Unit Tests
# Directly verifies all 18 Acceptance Criteria (FRID-01 to FRID-18)
# ============================================================================
$ErrorActionPreference = "Stop"

$baseDir = $PSScriptRoot
Set-Location $baseDir

Write-Host "Compiling Automated Unit Test Runner (Zero OpenSSL)..." -ForegroundColor Cyan

$sources = @(
    "tests/unit_test_runner.cpp",
    "engine/crypto/dssh.cpp",
    "engine/coding/gf256.cpp",
    "engine/coding/reed_solomon.cpp",
    "engine/coding/adaptive_chunker.cpp",
    "engine/chunking/chunk_manager.cpp",
    "engine/dht/dht_id.cpp",
    "engine/dht/routing_table.cpp",
    "engine/communication/protocol.cpp"
)

$outDir = "bin"
if (!(Test-Path $outDir)) { New-Item -ItemType Directory -Path $outDir | Out-Null }
$outExe = "$outDir/unit_tests.exe"

$cmd = "g++ -std=c++17 -O2 -I. -I third_party $($sources -join ' ') -lws2_32 -lbcrypt -o $outExe"
Invoke-Expression $cmd

if (Test-Path $outExe) {
    Write-Host "[SUCCESS] Running Unit Tests for Acceptance Criteria (FRID-01 to FRID-18):`n" -ForegroundColor Green
    & $outExe
} else {
    Write-Host "[ERROR] Compilation failed!" -ForegroundColor Red
    exit 1
}
