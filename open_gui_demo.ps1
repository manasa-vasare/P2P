# ============================================================================
# open_gui_demo.ps1 - Launch the Visual P2P Web Dashboard for Sprint 1
# ============================================================================
$ErrorActionPreference = "Stop"

$baseDir = $PSScriptRoot
$htmlPath = "$baseDir\web\index.html"

Write-Host "=================================================================" -ForegroundColor Cyan
Write-Host "    LAUNCHING RESILIENT P2P FILE STORAGE & RECOVERY DASHBOARD    " -ForegroundColor Cyan
Write-Host "=================================================================" -ForegroundColor Cyan
Write-Host "Opening Dashboard in default web browser..." -ForegroundColor Green
Write-Host "Dashboard path: $htmlPath" -ForegroundColor Gray

Start-Process $htmlPath

Write-Host "`n[SUCCESS] Dashboard opened in browser!" -ForegroundColor Green
Write-Host "You can now present the live visual cluster to your professor without any terminals." -ForegroundColor White
