@echo off
rem Hit Notifications Everywhere: prueba manual en la instalacion aislada (testinstall). Nunca toca D:\Juegos.
rem Pantalla completa 1080p, calidad consola, registro de golpes en logs\mkw.log. Solo el mod en prueba activo.
setlocal
set "GAME=%~dp0"
if /I "%GAME:~0,10%"=="D:\Juegos\" (echo Esta copia no debe estar en D:\Juegos & pause & exit /b 1)
if not exist "%GAME%mkw.exe" (echo No encuentro mkw.exe junto a este archivo. & pause & exit /b 1)
if not exist "%GAME%mods\hit-notifications\plugin\hit-notifications.dll" (echo Falta el mod hit-notifications. & pause & exit /b 1)
tasklist /FI "IMAGENAME eq mkw.exe" 2>nul | find /I "mkw.exe" >nul && (echo Ya hay un Mario Kart World abierto. Cierralo primero. & pause & exit /b 1)
set MKW_HIT_NOTIFICATIONS_LOG=1
set MKW_FULLSCREEN=1
set MKW_RESOLUTION=1080
set MKW_QUALITY=console
set MKW_MODS=hit-notifications
cd /d "%GAME%"
start "" "%GAME%mkw.exe" --play
