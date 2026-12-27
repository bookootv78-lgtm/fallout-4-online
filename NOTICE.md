# NOTICE

Fallout 4 Online is a fork of F4Multiplayer by Jolley71717 (GPL-3.0).

Upstream: https://github.com/Jolley71717/F4Multiplayer, merged up to tag v0.40.2 (version 0.40.2). The fork first branched from commit 754ae482697b25498eea232753e0e80939e02270 (version 0.29.9).

**This is a modified version.** Fallout 4 Online changed the files listed below, starting with v0.2.0. Everything
else is the upstream source as of the commit it was last merged up to. All of the original LICENSE (GPL-3.0), EXCEPTIONS and credit files
are kept unchanged. All changes are released under the same GPL-3.0 (with the upstream EXCEPTIONS).

Every changed file compared with upstream 0.29.9 (as of the code health pass after Fallout 4 Online v0.4.5):

- New: `launcher/` (Launcher.cs, build.cmd, Fallout4Online.ico, HOW TO PLAY.txt, server.txt), `tools/home-server/`, `common/TradeBook.h`,
  `src/Readable.*`, `src/game/Online.*`, `src/game/AltStart.*`, `src/game/Extras.*`, `tests/TradeBookTests.cpp`,
  `.github/workflows/dll-to-release.yml`, this NOTICE.md. (`common/JoinCode.h` and its tests, added in v0.3.0, were
  removed again: join codes went in v0.3.1.)
- Changed: README.md, xmake.lua, `common/Protocol.h`, `common/Server.cpp`, `common/FormTranslate.h`,
  `dist/F4Multiplayer.ini`, `dist/lang/en.txt`, `dist/lang/en-gb.txt`, `src/main.cpp`, `src/Config.h`,
  `src/ConfigRead.h`, `src/TextEnglish.h`, `src/net/Session.cpp`, `src/steam/Steam.*`, `src/steam/SteamApi.*`,
  `src/game/UiPages.*`, `src/game/UiSettingsRows.h`, `src/game/Party.cpp`, `src/game/Hotkeys.*`,
  `src/game/Downed.*`, `src/game/MapShare.cpp`, `src/game/WorldSync.cpp`, `src/game/RadiantSync.cpp`,
  `src/game/OpenMenus.h`, `tests/ProtocolSamples.h`, `tests/TextTests.cpp`, `tests/HostControlsTests.cpp`,
  `tests/SessionRulesTests.cpp`, `tests/UiSettingsRowsTests.cpp`.

You can see the exact changes with `git diff upstream/main HEAD` (upstream/main at 5339cd9189), or the changes up
to the 0.29.10 merge with `git diff 754ae482 HEAD`. Each version is also tagged (`v0.3.1-online` to
`v0.4.3-online`).

## Changes in Fallout 4 Online v0.2.0

The fork now carries its own additions; see "What Fallout 4 Online adds" in README.md. The changed files are
common/Protocol.h, common/FormTranslate.h, common/Server.cpp, common/TradeBook.h (new), src/game/Online.h/.cpp (new),
src/game/UiPages.*, src/game/Party.cpp, src/game/Hotkeys.*, src/game/UiSettingsRows.h, src/net/Session.cpp,
src/steam/*, src/Config.h, src/ConfigRead.h, src/TextEnglish.h, dist/F4Multiplayer.ini, dist/lang/en.txt,
dist/lang/en-gb.txt and tests (ProtocolSamples.h, TradeBookTests.cpp new, TextTests.cpp, HostControlsTests.cpp).
xmake.lua loads the xwin toolchain on Linux hosts too, so the Windows plugin can be cross-built there.
All of these changes are released under the same GPL-3.0 (with the upstream EXCEPTIONS). Upstream credits are unchanged.

## Changes in Fallout 4 Online v0.3.0

New: launcher/ (Launcher.cs, build.cmd, Fallout4Online.ico, HOW TO PLAY.txt), common/JoinCode.h and
tests/JoinCodeTests.cpp. Changed: src/game/UiPages.cpp (online-only start and join codes), src/steam/Steam.*
(OwnLobby), src/Config.h, src/ConfigRead.h, src/game/UiSettingsRows.h, src/TextEnglish.h, dist/F4Multiplayer.ini,
dist/lang/en.txt, dist/lang/en-gb.txt and tests/TextTests.cpp. Everything is released under the same GPL-3.0.
The protocol version is still 0.29.9.

## Changes in Fallout 4 Online v0.3.1

Every game is open: no passwords, no locks and no join codes. Changed files: common/Server.cpp, src/ConfigRead.h,
src/steam/Steam.cpp, src/game/UiPages.cpp, launcher/Launcher.cs, launcher/HOW TO PLAY.txt, dist/F4Multiplayer.ini,
dist/lang/en.txt, dist/lang/en-gb.txt, src/TextEnglish.h and tests/TextTests.cpp.

## Changes in Fallout 4 Online v0.3.2

Fast start and no main menu. New: src/game/AltStart.cpp/.h. Changed: src/main.cpp, src/net/Session.cpp,
src/game/UiPages.cpp, src/Config.h, src/ConfigRead.h (bAltStart, bAutoStart), dist/F4Multiplayer.ini,
launcher/Launcher.cs and launcher/HOW TO PLAY.txt.

## Changes in Fallout 4 Online v0.4.0

Co-op tuning and extras. New: src/game/Extras.cpp/.h (chat commands, weekly challenge, photo mode, host status file).
Changed: src/game/Downed.cpp (a revive uses the helper's stimpak), src/game/MapShare.cpp (shared places don't unlock
fast travel), src/game/WorldSync.cpp, src/game/Online.cpp, src/main.cpp, src/Config.h, src/ConfigRead.h,
dist/F4Multiplayer.ini (iBleedOutSeconds 30, iGroupDifficulty 25, iKeyPhoto), launcher/Launcher.cs (Import a
character) and launcher/HOW TO PLAY.txt.

## Changes in Fallout 4 Online v0.4.1

Changed: src/game/AltStart.cpp (clears the skipped opening's fade, screen effects and control locks),
launcher/Launcher.cs and launcher/HOW TO PLAY.txt.

## Changes in Fallout 4 Online v0.4.2

Changed: src/game/AltStart.cpp (every new character starts in Diamond City), launcher/Launcher.cs and
launcher/HOW TO PLAY.txt.

## Changes in Fallout 4 Online v0.4.3

New: launcher/server.txt, tools/home-server/ (README.txt, install-server.ps1, server-console.cmd, test-server.ps1).
Changed: launcher/Launcher.cs (PLAY ON SERVER, Change server...), launcher/HOW TO PLAY.txt, README.md.

## Changes in Fallout 4 Online v0.4.8: one server only

Fallout 4 Online is played on one always-on server, and the launcher connects to it by itself. The docs and texts
no longer talk about hosting a game or joining someone else's: README.md, launcher/HOW TO PLAY.txt,
launcher/server.txt, launcher/Splash.cs, docs/TWO-PC-TEST.md, tools/home-server/README.txt, installer/README.md and
installer/Fallout4Online-Setup.nsi. src/game/Extras.cpp: /preset (a host's rule preset) says the server sets the
rules when the game plays on the server (new text key extras.preset_server in src/TextEnglish.h, dist/lang/en.txt,
dist/lang/en-gb.txt and tests/TextTests.cpp). F4Multiplayer's hosting and joining code stays in the source: the
server and the networking are built on it, and the launcher's game just doesn't offer it.

## Upstream F4Multiplayer 0.29.10 merged (Fallout 4 Online v0.4.9)

F4Multiplayer 0.29.10 (2026-12-08) and the fixes upstream merged on 2026-12-09 were merged in unchanged, by
Jolley71717 and F4Multiplayer's contributors (GPL-3.0): server-side checks against modified clients (shared kill XP,
quest completions and terminal choices, the session clock, takes from containers another player built, remote
explosions, locks and equipment removal, companion claims), a per-settlement build share (`--max-share`), smoother
stand-in movement at ledges and after jumps, and armor-mod and armor-only outfit fixes on stand-ins. Every fork
feature (chat, trading, fast start, Downed/respawn, extras, launcher) is kept. Where both changed the same lines: src/game/Companions.cpp (a fallen companion's notice
comes at the refusal, the owner's at the dismissal), common/Server.cpp (--server-clock first, else upstream's clock pace;
upstream's kill credit and the fork's leaderboard both count a kill; the console's say and clock both kept). The
protocol version is now 0.29.10, which still joins 0.29.x.

Ideas looked at, no code copied: Skyrim Together Reborn 1.8.4 (TiltedEvolution, GPL-3.0) fixes for clicks leaking
through unpaused menus, a leaked ExtraDataList lock and a server switch that turns typed console commands off.

## Changes in Fallout 4 Online v0.4.9: emotes, titles, daily login rewards, the bounty board, season events, clans, the mailbox and patch notes

New: common/OnlineSocial.h (emotes, titles earned on the leaderboard, daily login streaks, the bounty board's daily jobs, season events, clans, the mailbox, patch notes), tests/OnlineSocialTests.cpp.
Changed: common/Server.cpp and common/Server.h (!emotes and each emote, !titles, !daily, !board (three jobs a day,
paid in caps once each), !season (themed weeks when the daily reward and the board pay double), !clan and !c (`--clans-file`: clan tags before chat, clan chat), !news (`--news-file`: patch notes, the first line said on join), !mail (`--mail-file`: notes read to a player when they next join); a title before each chat line and
in !players; `--daily-file` pays a server character's first join of each day in caps, more for each day in a row; the daily
reward and the board are kept by the server character the server accepted, and count only what the server saw), common/OnlineExtras.h (FindByName), common/Protocol.h
(kDailyReward 209: the caps the player's game gives them), common/FormTranslate.h, src/net/Session.cpp and
src/game/Extras.cpp (the caps given once the game is settled), server/main.cpp (`--daily-file`, `--mail-file`, `--clans-file`, `--news-file`, backed up with the
others), tools/home-server/install-server.ps1 (`--daily-file daily.txt --mail-file mail.txt --clans-file clans.txt --news-file news.txt`; copies the new
tools/home-server/news.txt), launcher/HOW TO PLAY.txt, tests/ProtocolSamples.h.

## Upstream F4Multiplayer 0.32.0 merged (after Fallout 4 Online v0.4.9)

F4Multiplayer 0.30.0, 0.30.1, 0.31.0, 0.31.1 and 0.32.0, by Jolley71717 and F4Multiplayer's contributors (GPL-3.0),
were merged in: shared kill moves, weather and drinking; companions wearing the gear they are given; crash fixes;
more server checks (map markers, far-away NPCs, pickups); no saving while down or dead; higher limits for looks,
settlements and drops; container gifts on by default; and many sync fixes. Every fork feature is kept. Conflicts were
resolved in src/game/MapShare.cpp (a friend's discovery still never opens fast travel), src/game/UiMainMenuEntry.cpp,
src/game/Party.cpp, src/game/UiSettingsRows.h, src/net/Session.cpp and tests/SessionRulesTests.cpp. Fallout 4
Online's own message types in common/Protocol.h moved to 236 and up, since 0.32.0 uses 203 and 204. The protocol
version is now 0.32.0, which does not join 0.31 or older.

## Upstream F4Multiplayer 0.34.1 merged (after Fallout 4 Online v0.4.9)

F4Multiplayer 0.32.1, 0.33.0, 0.34.0 and 0.34.1, by Jolley71717 and F4Multiplayer's contributors (GPL-3.0), were
merged in: the voice chat settings page, mic test and talk icon (contributed to F4Multiplayer by one of its players);
shared Automatron robots, Contraptions Workshop machines, power armor entry and frames; built switches, generators,
doors and artillery that work for everyone; quest fixes for players frozen or killed by another player's quest
scene; and many sync fixes. Every fork feature is kept. Conflicts were resolved in src/net/Session.cpp,
tests/ProtocolSamples.h and tests/UiSettingsRowsTests.cpp. The protocol version is now 0.34.1, which joins 0.34.0
but not 0.33 or older.

## Upstream F4Multiplayer 0.37.0 merged (after Fallout 4 Online v0.4.9)

F4Multiplayer 0.34.2, 0.35.0, 0.36.0 and 0.37.0, by Jolley71717 and F4Multiplayer's contributors (GPL-3.0), were
merged in: encrypted joins by address (the dedicated server too) with a password proof instead of the password itself;
sharing the stories of quest mods (beta); a shared radio; real enemy hits; creature kill moves and grabs; who may build
in the host's settlements; and pings with words about them. Every fork feature is kept (the host page still has no
lock or password buttons). The fork's own message types moved to gaps upstream leaves unused (client to server
90-92; server to client 143, 144, 147-150 and 163), because upstream reached 236-244. The protocol version is now 0.37.0, which does not join 0.36 or older.
## Changes after Fallout 4 Online v0.4.8: bot players

New: common/BotFollow.h and tests/BotFollowTests.cpp (a bot player stays with a player), tools/home-server/start-bot.cmd.
Changed: bot/main.cpp (--follow, --level, --character, --plugins-file, --load-order-of), common/Server.h and
common/Server.cpp (Options::botsFile: a bot's level stays out of the session's NPC level and legendary chance, and a
bot is not on the leaderboard or in an event's score), server/main.cpp (--bots-file), tests/ServerSessionTests.cpp,
tools/home-server/README.txt and tools/home-server/install-server.ps1.

## Upstream F4Multiplayer 0.40.2 merged (after Fallout 4 Online v0.4.9)

F4Multiplayer 0.38.0, 0.39.0, 0.40.0, 0.40.1 and 0.40.2, by Jolley71717 and F4Multiplayer's contributors (GPL-3.0),
were merged in: hugs, high fives, holding hands and more emotes; direct gifts to a friend; answering a ping; sneaking
for two; seeing the piece a friend places; vertibirds and elevators carrying players together; experimental support
for Fallout 4 1.11.169, 1.11.191 and 1.11.221; the Overboss Colter fight; a crash fix near settlements others built in;
turrets that are down for everyone and repairable by a friend. Upstream's own text chat box (Y) is kept, but its lines
go the fork's way (the server's ! commands, titles and mutes still apply). The fork's trades stay (common/TradeBook.h
is now common/OnlineTradeBook.h, as upstream has a src/game/TradeBook.h of its own). The one server turns upstream's
"everybody down, start again together" off (--no-group-restart): it has its own respawn. Message types became two
bytes upstream, so the fork's own moved to 1000 and up for good. The protocol version is now 0.40.2, which joins
0.40.x but not 0.39 or older.
