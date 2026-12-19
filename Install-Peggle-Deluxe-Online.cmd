@echo off
rem Peggle Online: double-click to install the mod for Peggle Deluxe (requires Peggle Deluxe on Steam)
powershell -NoProfile -ExecutionPolicy Bypass -Command "$env:PEGGLE_GAME='deluxe'; irm https://raw.githubusercontent.com/GiacomoCunardi2005/peggle-online/v4.3/install.ps1 | iex"
echo.
pause
