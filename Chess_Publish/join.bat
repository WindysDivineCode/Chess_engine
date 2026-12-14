@echo off
cd /d "%~dp0"
set /p ADDRESS=Host IP address: 
chess.exe join %ADDRESS%
pause
