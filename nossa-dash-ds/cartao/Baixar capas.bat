@echo off
rem Abre o programa que baixa as capas dos jogos deste cartao.
chcp 65001 >nul
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0NossaDash\sistema\baixar-capas.ps1"
echo.
pause
