@echo off
setlocal
cd /d "%~dp0"

net session >nul 2>&1
if errorlevel 1 (
    echo Please right-click this file and choose "Run as administrator".
    pause
    exit /b 1
)

if not exist "VC_redist.x64.exe" (
    echo VC_redist.x64.exe is missing.
    pause
    exit /b 1
)

echo Installing Microsoft Visual C++ 2015-2019 x64 runtime...
"%~dp0VC_redist.x64.exe" /install /quiet /norestart
if errorlevel 1 (
    echo Installation failed. Install Windows 7 SP1 and SHA-2 updates first.
    pause
    exit /b 1
)

echo Runtime installation completed. You can now run QtGpioControl.exe.
pause
