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
5. PLAYERS: nothing to type. There is one server and every player's launcher connects to it by itself: its
   address goes in server.txt in the installer (makensis -DSERVER_ADDRESS=...) and in every update zip. Players
   can't host and can't pick another server.
   A player in the SAME house as the server may need the server PC's local address (e.g. 192.168.1.50) in their
   server.txt instead, because many routers can't loop back to their own public address.

PUBLIC SERVER (Fallout 4 Online 0.4.7): the install sets these up by itself.
- Rules: each player plays the story on their own, enemies are tougher for groups, at most 6 players.
- The server keeps the time of day itself (the same for everyone, moving on even with nobody on).
- Every day at 5 AM (this PC's time) the server warns everyone, restarts, and the dead come back. The world, bans and
  companions are copied to backups\ first (the last 7 kept). -RestartAt "" turns the restart off.
- Companions and Dogmeat stay with whoever recruits them first, even while they're away, until they send them away
  (or the companion fell and a daily reset came). A companion who dies, or lies down 60 seconds without a stimpak
  (--companion-fall 60), is lost for good to the player who had them; others can recruit them after the reset.
  Kept in companions.txt.
- Karma (karma.txt): people only know what they saw, or what someone told them. Attack or kill someone who wasn't
  hostile and the people who could see it (not animals) tell their own town later: one witness is a rumour, two or
  more make it known, and witnesses who die first tell nobody. Towns don't share news by themselves; a follower who
  quits goes back to where they were recruited and tells what they saw. A town that distrusts you shows it on the way
  in and Charisma is lower there; good-natured followers won't join you there. Old news fades after 3 days and is
  gone after 7. Followers have loyalty: running while they're down, or (Preston, Piper, Nick, Codsworth, Curie,
  Hancock, Deacon, Danse, MacCready) watching you do evil costs it; at zero they quit, are free for anyone else, and
  won't follow you for 3 days. Everyone: !karma.
- Server characters: everyone plays a character made for this server. A character from single player or from
  before (above level 2 the first time it joins) is refused, and so is one that gained levels away from the server;
  the game then offers to start a new character. Kept in characters.txt (delete a line to let that character be
  judged again, delete the file to start over). Saved to backups\ with the world.
- welcome.txt: said in chat to everyone who joins. Edit it in Notepad; the next restart uses it.
- Admins: admin-password.txt holds the admin password (made at random by the install, printed at its end). In the
  game's chat type !login <password> once; from then on that PC is an admin. Admins: !players, !kick <n>, !ban <n>,
  !mute <n>, !unmute <n>, !say <text>. Everyone: !help, !players.
- Discord: in Discord, Server Settings > Integrations > Webhooks > New Webhook > Copy Webhook URL. Paste it as the only
  line of discord-webhook.txt in the server's folder. Joins and leaves show in that channel within a minute.

Admin console: run C:\F4MPServer\server-console.cmd as administrator. Type help, players, kick <n>, ban <n>, bans,
unban <n>, say <text>. Close the window and the background server starts again.
Logs: C:\F4MPServer\server.log. World: C:\F4MPServer\session.dat (back it up now and then). Bans: bans.txt.
Updating: when a new Fallout 4 Online version comes out, run install-server.ps1 again with the new F4MPServer.exe.
Every player must use the same version (major.minor) as the server.

BOT PLAYERS: programs that join as players and stay with one (no game needed, almost no CPU or memory).
- bots.txt in the server's folder names them: one line each, 16 letters and digits of your choosing from 0-9 and A-F
  (e.g. B0700000000000A1). Add --bots-file bots.txt to server-args.txt; the next restart reads it. A bot's level and
  score then don't count: enemies stay at the players' level, and bots are not on the leaderboard.
- Start one on the server PC:  start-bot.cmd Buddy B0700000000000A1     (name, then its line from bots.txt)
  It joins, waits for a player, and follows the first one it hears: walks when near, runs when far, goes through
  doors after them. It moves in straight lines (it can't see walls) and doesn't fight yet. Each line of bots.txt has
  a place of its own beside --max-players, which counts people only. Close its window to make it leave.
- An AI player is a bot player whose words a program decides:
      start-ai-player.cmd Darlene B0700000000000A1 heard.jsonl says.txt [dislikes.txt]
  It starts where every player starts, in Diamond City's market, and strolls around it (it never leaves). If the
  program says nothing 8 seconds after a player greets or names it, it answers by itself. It writes what it hears
  to the first file (a JSON object a line), and says each line added to the second: plain words are typed in the text chat, and a recorded line of a voiced mod
  (tools/linecatalog.py lists a mod's) is said aloud to whoever is near. It takes a party invitation unless the
  third file says it dislikes who asks (name|-1 a line).
- Shown as a mod's character: players see a bot player as a settler unless you vouch for another look. Put the NPC in
  looks.txt in the server's folder, one a line as  Plugin.esp|00ABCD  (the mod's plugin and the NPC's form ID in it),
  add --looks-file looks.txt to server-args.txt, restart, and give start-ai-player.cmd  Plugin.esp:00ABCD  (a colon
  there, not the bar) as its sixth word. Only for a mod mod-rules.txt requires of everyone. The NPC's own scripts then run on the stand-in in
  every player's game: try it with one character before the rest.
- Never start F4MPBot.exe without --load-order-of (start-bot.cmd gives it): the server refuses it.

Not on a dedicated server yet: shared settlement building and settlement attacks (everyone builds their own).
