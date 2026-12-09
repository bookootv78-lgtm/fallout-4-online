FALLOUT 4 ONLINE - DEDICATED SERVER ON A HOME PC (v0.4.3)
=========================================================
The server (F4MPServer.exe) runs the multiplayer session without Fallout 4, so the PC needs no graphics card
and almost no CPU or memory. Any Windows 10 or 11 PC that stays on is enough.

Files: F4MPServer.exe (the server), F4MPBot.exe (fake player, for the test), install-server.ps1, server-console.cmd,
test-server.ps1. All of them go in one folder on the server PC.

1. TEST (optional, 10 seconds): in that folder, Shift+right-click > Open PowerShell window here, then
       powershell -ExecutionPolicy Bypass -File .\test-server.ps1
   It should say TEST PASSED.
2. ADDRESS: make a free account at https://www.duckdns.org and add a name (e.g. myf4server). Copy your token.
   A home internet address can change; DuckDNS keeps the name pointed at it.
3. INSTALL: open PowerShell as administrator in that folder and run
       powershell -ExecutionPolicy Bypass -File .\install-server.ps1 -DuckDnsDomain myf4server -DuckDnsToken YOUR-TOKEN
   It installs to C:\F4MPServer, opens the firewall, asks the router to forward UDP 7779, starts the server now and
   at every boot, and keeps the PC from sleeping. Game rules: add e.g. -ExtraArgs "--friendly-fire --group-difficulty 25"
   (all options are listed at the top of server/main.cpp in the source).
4. ROUTER: if the script says the router didn't accept UPnP, open the router's page and forward UDP port 7779 to this
   PC's local address (the script prints it), and reserve that address for this PC.
5. PLAYERS: in the launcher, Change server... > myf4server.duckdns.org, then PLAY ON SERVER.
   Players in the SAME house as the server may need the server PC's local address (e.g. 192.168.1.50) instead,
   because many routers can't loop back to their own public address.

Host controls: run C:\F4MPServer\server-console.cmd as administrator. Type help, players, kick <n>, ban <n>, bans,
unban <n>. Close the window and the background server starts again.
Logs: C:\F4MPServer\server.log. World: C:\F4MPServer\session.dat (back it up now and then). Bans: bans.txt.
Updating: when a new Fallout 4 Online version comes out, run install-server.ps1 again with the new F4MPServer.exe.
Every player must use the same version (major.minor) as the server.

Not on a dedicated server yet: shared settlement building and settlement attacks (everyone builds their own).
