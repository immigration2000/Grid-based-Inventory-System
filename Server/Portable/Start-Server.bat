@echo off
setlocal
title DeltaForce Inventory Server
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Server\Start-PortableServer.ps1" %*
set "serverExitCode=%ERRORLEVEL%"
echo.
echo Server stopped. Exit code: %serverExitCode%
pause
exit /b %serverExitCode%
