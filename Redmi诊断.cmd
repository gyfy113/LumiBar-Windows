@echo off
setlocal
pushd "%~dp0"
powershell.exe -NoProfile -File "%~dp0RedmiCheck.ps1"
pause
popd
