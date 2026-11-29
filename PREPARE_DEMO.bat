@echo off
title Prepare Clean Demonstration State
cd /d "%~dp0"

echo ======================================================================
echo    P2P Resilient File Storage Engine - Clean Demo Reset
echo ======================================================================
echo.
echo Cleaning cached test files and manifests from data/ directory...

taskkill /f /im p2p_node.exe >nul 2>&1

if exist "data" (
    for /d %%d in (data\*) do (
        if exist "%%d\shards" del /q /f "%%d\shards\*" >nul 2>&1
        if exist "%%d\manifests" del /q /f "%%d\manifests\*" >nul 2>&1
    )
)

echo [OK] Previous test files wiped cleanly!
echo [OK] Ready for tomorrow's live demonstration.
echo.
pause
