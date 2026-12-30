@echo off
setlocal
pushd "%~dp0"
powershell.exe -NoProfile -File "%~dp0DeviceCheck.ps1"
pause
popd
