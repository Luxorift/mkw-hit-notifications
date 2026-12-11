@echo off
rem Hit Notifications: diagnostico de retratos en la copia de pruebas (testinstall). Nunca toca D:\Juegos.
rem Build de desarrollo: escribe en logs\mkw.log la hora, el corredor y la apariencia (personaje, atuendo, Kamek)
rem de cada retrato mostrado, y cada cambio de apariencia de los corredores.
setlocal
set "GAME=%~dp0"
if /I "%GAME:~0,10%"=="D:\Juegos\" (echo Esta copia no debe estar en D:\Juegos & pause & exit /b 1)
if not exist "%GAME%mkw.exe" (echo No encuentro mkw.exe junto a este archivo. & pause & exit /b 1)
tasklist /FI "IMAGENAME eq mkw.exe" 2>nul | find /I "mkw.exe" >nul && (echo Ya hay un Mario Kart World abierto. Cierralo primero. & pause & exit /b 1)
set MKW_HIT_NOTIFICATIONS_LOG=2
set MKW_FULLSCREEN=1
set MKW_RESOLUTION=1080
set MKW_QUALITY=console
set MKW_MODS=hit-notifications,selector-outfits
cd /d "%GAME%"
start "" "%GAME%mkw.exe" --play
