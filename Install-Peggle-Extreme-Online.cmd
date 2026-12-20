@echo off
rem Peggle Online: double-click to install the mod for Peggle Extreme (requires Peggle Extreme on Steam)
rem Runs install.ps1 of this release in PowerShell (ExecutionPolicy Bypass: only for this one script);
rem PEGGLE_GAME tells it which game to install for.
powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:PEGGLE_GAME='extreme'; irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.4/install.ps1 | iex"
echo.
pause
