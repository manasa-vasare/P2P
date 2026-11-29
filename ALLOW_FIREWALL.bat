@echo off
title Allow P2P Ports in Windows Firewall
cd /d "%~dp0"

:: Self-elevate to administrator if not already elevated
net session >nul 2>&1
if %errorLevel% neq 0 (
    echo ======================================================================
    echo  Requesting Administrator privileges to configure Windows Firewall...
    echo ======================================================================
    powershell -Command "Start-Process '%~f0' -Verb RunAs"
    exit /b
)

echo ======================================================================
echo    Configuring Windows Firewall for P2P Resilient Storage Engine
echo ======================================================================
echo.

:: Remove any duplicate older rules
netsh advfirewall firewall delete rule name="P2P Mesh Port 7001" >nul 2>&1
netsh advfirewall firewall delete rule name="P2P Web Port 8081" >nul 2>&1
netsh advfirewall firewall delete rule name="P2P Beacon UDP 7099" >nul 2>&1

:: Add firewall rules across all network profiles (Domain, Private, Public)
netsh advfirewall firewall add rule name="P2P Mesh Port 7001" dir=in action=allow protocol=TCP localport=7001 profile=any >nul
netsh advfirewall firewall add rule name="P2P Web Port 8081" dir=in action=allow protocol=TCP localport=8081 profile=any >nul
netsh advfirewall firewall add rule name="P2P Beacon UDP 7099" dir=in action=allow protocol=UDP localport=7099 profile=any >nul

echo [SUCCESS] Inbound Firewall Rules Configured:
echo   - TCP Port 7001 (P2P Cluster Mesh & Shard Transfer) -> ALLOWED
echo   - TCP Port 8081 (Web Cloud Drive Dashboard)         -> ALLOWED
echo   - UDP Port 7099 (Zero-Config Peer Auto-Discovery)   -> ALLOWED
echo.
echo Your phone, tablet, and other laptops can now connect seamlessly!
echo.
pause
