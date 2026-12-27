@echo off
rem Fallout 4 Online autotest: starts the game through the launcher, plays a short route, checks, quits,
rem then tests the server with fake players. Hands off the keyboard and mouse while it runs (about 5 minutes).
title Fallout 4 Online autotest
powershell -NoProfile -ExecutionPolicy Bypass -File "%~dp0autotest.ps1" %*
echo.
pause
