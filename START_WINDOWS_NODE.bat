@echo off
title Start Windows Node (Pure P2P)
cd /d "%~dp0"
echo ========================================================
echo   Launching Pure P2P Node 1 (Windows Host)
echo ========================================================

REM Ensure libcrypto DLL is present in bin/
if not exist "bin\libcrypto-3-x64.dll" (
    if exist "deploy\bin\libcrypto-3-x64.dll" (
        copy /y "deploy\bin\libcrypto-3-x64.dll" "bin\libcrypto-3-x64.dll" >nul
    ) else if exist "third_party\openssl\bin\libcrypto-3-x64.dll" (
        copy /y "third_party\openssl\bin\libcrypto-3-x64.dll" "bin\libcrypto-3-x64.dll" >nul
    )
)

REM Automatically discover local IPv4 address (Active Wi-Fi / Default Gateway route)
set LOCAL_IP=
for /f "usebackq tokens=*" %%i in (`powershell -NoProfile -Command "(Get-NetRoute -DestinationPrefix '0.0.0.0/0' -ErrorAction SilentlyContinue | Get-NetIPAddress -AddressFamily IPv4 -ErrorAction SilentlyContinue).IPAddress | Select-Object -First 1"`) do (
    set LOCAL_IP=%%i
)

if "%LOCAL_IP%"=="" (
    for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4 Address" ^| findstr "192.168.1."') do (
        set LOCAL_IP=%%a
        goto :found_ip
    )
    for /f "tokens=2 delims=:" %%a in ('ipconfig ^| findstr /c:"IPv4 Address" ^| findstr /v "192.168.80." ^| findstr /v "192.168.110."') do (
        set LOCAL_IP=%%a
        goto :found_ip
    )
)

:found_ip
REM Trim leading whitespace
for /f "tokens=* delims= " %%a in ("%LOCAL_IP%") do set LOCAL_IP=%%a

if "%LOCAL_IP%"=="" set LOCAL_IP=127.0.0.1

echo Detected Node IP: %LOCAL_IP%
echo Port: 7001 ^| Web Dashboard: http://localhost:8081
echo.

start "" "http://localhost:8081"
bin\p2p_node.exe --daemon --port 7001 --bind 0.0.0.0 --announce-ip %LOCAL_IP% --web-port 8081
pause
