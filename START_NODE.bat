@echo off
title Pure P2P Storage Engine - Decentralized Swarm Node
cd /d "%~dp0"

echo ======================================================================
echo    Pure P2P Resilient Distributed Storage Engine (C++17)
echo    Zero-Config 1-Click Swarm Launch
echo ======================================================================
echo.

REM 1. Copy required Windows runtime DLLs if missing
if not exist "bin\libcrypto-3-x64.dll" (
    if exist "deploy\bin\libcrypto-3-x64.dll" (
        copy /y "deploy\bin\libcrypto-3-x64.dll" "bin\libcrypto-3-x64.dll" >nul
    ) else if exist "third_party\openssl\bin\libcrypto-3-x64.dll" (
        copy /y "third_party\openssl\bin\libcrypto-3-x64.dll" "bin\libcrypto-3-x64.dll" >nul
    )
)

REM 2. Automatic IPv4 Detection (Priority: Active Gateway Route -> Wi-Fi -> LAN -> Localhost)
set LOCAL_IP=
for /f "usebackq tokens=*" %%i in (`powershell -NoProfile -Command "(Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue).IPAddress | Select-Object -First 1"`) do (
    set LOCAL_IP=%%i
)

if "%LOCAL_IP%"=="" (
    for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4 Address" ^| findstr "192.168."') do (
        set LOCAL_IP=%%a
        goto :clean_ip
    )
    for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4 Address" ^| findstr "10."') do (
        set LOCAL_IP=%%a
        goto :clean_ip
    )
    for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4 Address"') do (
        set LOCAL_IP=%%a
        goto :clean_ip
    )
)

:clean_ip
for /f "tokens=* delims= " %%a in ("%LOCAL_IP%") do set LOCAL_IP=%%a
if "%LOCAL_IP%"=="" set LOCAL_IP=127.0.0.1

echo [*] Detected Active Local IP: %LOCAL_IP%
echo [*] P2P TCP Mesh Port:        7001
echo [*] Auto-Discovery Beacon:    UDP 7099 (Zero-Config Broadcast)
echo [*] Web Cloud Drive:          http://localhost:8081
echo.
echo Launching node and opening Web Dashboard...

REM 3. Open Web UI in default browser
start "" "http://localhost:8081"

REM 4. Launch Decentralized Node Engine with Auto-Discovery
bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip %LOCAL_IP% --web-port 8081 --storage data/node_7001
pause
