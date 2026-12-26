@echo off
rem Starts a bot player on this PC's Fallout 4 Online server (README.txt, "BOT PLAYERS").
rem   start-bot.cmd NAME IDENTITY     NAME: what players see. IDENTITY: its line in bots.txt (16 of 0-9 A-F).
rem Run it in the server's folder (the one with session.dat). It follows the first player it hears; close the window
rem and it leaves.
if "%~2"=="" (
  echo Usage: start-bot.cmd NAME IDENTITY     e.g. start-bot.cmd Buddy B0700000000000A1
  exit /b 2
)
cd /d "%~dp0"
if not exist session.dat if exist ..\session.dat cd ..
if not exist session.dat (
  echo session.dat is not here: put start-bot.cmd in the server's folder.
  exit /b 2
)
findstr /i /x /c:"%~2" bots.txt >nul 2>&1
if errorlevel 1 (
  echo %~2 is not a line of bots.txt in this folder: add it, add --bots-file bots.txt to server-args.txt, and restart the server first.
  exit /b 2
)
set "BOT=%~dp0F4MPBot.exe"
if not exist "%BOT%" set "BOT=%~dp0kit\F4MPBot.exe"
"%BOT%" --server 127.0.0.1:7779 --load-order-of session.dat --name "%~1" --identity %~2 --character %~2 --level 1 --follow any
echo The bot stopped (exit code %errorlevel%: 3 refused, 4 disconnected by the server).
