# Fallout 4 Online autotest

A program that plays the real game for you and gives one line: `PASS: all 22 checks in 5.1 min`, or
`FAIL: 2 of 22 checks failed - Pip-Boy is worn; safe time ends`. Run it before every release.

## On the PC that plays (Shadow)

Put `autotest.ps1`, `RUN-AUTOTEST.cmd` and `../soak.ps1` in `Fallout 4 Online\tests\`, and the build's
`F4MPServer.exe` + `F4MPBot.exe` in `Fallout 4 Online\tests\bin\`. Double-click `RUN-AUTOTEST.cmd` and leave the
keyboard and mouse alone for about 5 minutes.

It:

1. checks the launcher, MO2, the plugin and .NET 4.8 are there;
2. turns on the plugin's test channel (`bDevChannel`, docs/DEV-CHANNEL.md) in
   `MO2\overwrite\F4SE\Plugins\F4Multiplayer.ini` for this run only and puts the file back byte for byte afterwards;
3. starts `Fallout 4 Online.exe` like a player, which joins the server in `server.txt`;
4. once in the world, reads the plugin's `online` line every second and checks: the launcher opened, the main menu was
   skipped, the safe time started and ended, the Pip-Boy is worn, no god mode, not left unhittable, joined the server,
   fast travel is off on the server; then presses W (the character must move) and Tab twice (the Pip-Boy must open and
   close), reads health, and stays 30 s;
5. takes a screenshot, quits with `qqq`, and fails on any new `F4Multiplayer-crash-*.txt`;
6. runs `soak.ps1 -Public`: the server with the public rules (PvP, loot turns, reset of the dead, own story, kept
   companions) and five fake players that shoot, loot, open doors, run a companion, crash and rejoin, join late;
7. writes `test-results\<time>\report.txt`, `results.json`, `screenshot.png`, the logs, and `test-results\latest.txt`.

Options: `-NoGame` (server test only), `-NoServer`, `-KeepGame` (leave the game running), `-WorldMinutes 6`,
`-StaySeconds 30`. It refuses to run on a Steam install of Fallout 4: only the Fallout 4 Online folder's own copy.

## On every push (GitHub Actions)

`build.yml` runs the unit tests (loot turns, PvP rules, companions, the daily reset, the server's chat commands...) and
then `soak.ps1 -Public` with the freshly built server and bot.

## What it can't check

How the game feels, whether two real players see each other move smoothly, whether a fight between two people is fair,
quest scripts deep into the story. Those still need two people playing together (docs/TWO-PC-TEST.md).

## Also in the loop

- `netsim` (a bad connection for 20 s) and `fuzz` (300 rounds of broken server messages) in the game run.
- Papyrus logging on for the run; script errors that name Fallout 4 Online fail it.
- `botsoak.ps1 -Bin tests\bin -Minutes 2`: a crowd of Fake Testers, a server restart halfway, memory growth.
- The player's own saves are moved to `test-results\<time>\player-saves` for the run, so every run plays a new character, and moved back afterwards (checked byte for byte). If a run is cut off (the window closed, the PC restarted), move them back to `MO2\profiles\Fallout 4 Online\saves` by hand: the next run refuses to start until you do.
- Every save the game makes during a run is moved to `test-results\<time>\saves`.
- CI (tests.yml): the unit tests again under AddressSanitizer + UndefinedBehaviorSanitizer.
