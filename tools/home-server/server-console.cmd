@echo off
rem Stops the background server and runs it in this window so you can type host controls
rem (help, players, kick <n>, ban <n>, bans, unban <n>). Close this window when done: the background server starts again.
cd /d "%~dp0"
schtasks /end /tn "Fallout 4 Online server" >nul 2>&1
taskkill /im F4MPServer.exe /f >nul 2>&1
timeout /t 2 /nobreak >nul
set /p ARGS=<server-args.txt
F4MPServer.exe %ARGS%
schtasks /run /tn "Fallout 4 Online server" >nul
