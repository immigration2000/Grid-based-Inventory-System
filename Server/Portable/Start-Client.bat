@echo off
setlocal
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Start-Client.ps1" %*
set "clientExitCode=%ERRORLEVEL%"
if not "%clientExitCode%"=="0" pause
exit /b %clientExitCode%
