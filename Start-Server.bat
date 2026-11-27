@echo off
setlocal
title Grid Inventory - Local API
powershell.exe -NoLogo -NoProfile -ExecutionPolicy Bypass -File "%~dp0Server\Start-LocalApi.ps1" %*
set "serverExitCode=%ERRORLEVEL%"
echo.
echo Server stopped. Exit code: %serverExitCode%
pause
exit /b %serverExitCode%
