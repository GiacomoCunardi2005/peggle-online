@echo off
rem Peggle Online: double-click to install the mod for Peggle Extreme (requires Peggle Extreme on Steam)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:PEGGLE_GAME='extreme'; irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.2/install.ps1 | iex"
echo.
pause
