@echo off
cd /d "%~dp0" || exit /b 1
NeuralingsServer.exe
if errorlevel 1 pause
