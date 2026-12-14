@echo off
cd /d "%~dp0"
ipconfig | findstr IPv4
echo Give your friend your address, then wait for them to join.
chess.exe host
pause
