@echo off
rem Partida de prueba de Hit Notifications en la instalacion aislada (testinstall), nunca en D:\Juegos.
rem Pantalla completa 1080p como tu instalacion habitual y registro de golpes en logs\mkw.log.
setlocal
set "GAME=%~dp0"
if /I "%GAME:~0,10%"=="D:\Juegos\" (echo Esta copia no debe estar en D:\Juegos & pause & exit /b 1)
set MKW_HIT_NOTIFICATIONS_LOG=1
set MKW_FULLSCREEN=1
set MKW_RESOLUTION=1080
set MKW_QUALITY=console
cd /d "%GAME%"
start "" "%GAME%mkw.exe" --play
