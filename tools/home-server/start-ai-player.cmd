@echo off
rem Starts an AI player on this PC's Fallout 4 Online server (README.txt, "BOT PLAYERS"): a bot player whose words are
rem decided by a program that reads what it hears and writes what it says (the AI Control Center's mind.js).
rem   start-ai-player.cmd NAME IDENTITY EVENTSFILE LINESFILE [OPINIONSFILE] [LOOK]
rem     NAME: what players see. IDENTITY: its line in bots.txt (16 of 0-9 A-F).
rem     EVENTSFILE: what it hears is added here. LINESFILE: each line added here it says. OPINIONSFILE: who it dislikes
rem     ("-" for none). LOOK: the mod character it is shown as, Plugin.esp:00ABCD (a colon here, not the bar looks.txt
rem     has: a bar is a pipe to this script). Only where looks.txt in this folder names it and server-args.txt has
rem     --looks-file looks.txt.
rem Run it in the server's folder (the one with session.dat). It starts where players start, in Diamond City's market, and strolls there; close the window and it leaves.
if "%~4"=="" (
  echo Usage: start-ai-player.cmd NAME IDENTITY EVENTSFILE LINESFILE [OPINIONSFILE] [LOOK]
  exit /b 2
)
cd /d "%~dp0"
if not exist session.dat if exist ..\session.dat cd ..
if not exist session.dat (
  echo session.dat is not here: put start-ai-player.cmd in the server's folder.
  exit /b 2
)
findstr /i /x /c:"%~2" bots.txt >nul 2>&1
if errorlevel 1 (
  echo %~2 is not a line of bots.txt in this folder: add it, add --bots-file bots.txt to server-args.txt, and restart the server first.
  exit /b 2
)
set "BOT=%~dp0F4MPBot.exe"
if not exist "%BOT%" set "BOT=%~dp0kit\F4MPBot.exe"
set "OPINIONS="
if not "%~5"=="" if not "%~5"=="-" set OPINIONS=--opinions-file "%~5"
set "LOOK="
if not "%~6"=="" set LOOK=--look "%~6"
"%BOT%" --server 127.0.0.1:7779 --load-order-of session.dat --name "%~1" --identity %~2 --character %~2 --level 1 --social 1 --chat-answers 0 --start diamond-city --events-file "%~3" --lines-file "%~4" %OPINIONS% %LOOK%
echo The AI player stopped (exit code %errorlevel%: 2 an option this F4MPBot.exe does not know - install the updated kit; 3 refused; 4 disconnected by the server).
