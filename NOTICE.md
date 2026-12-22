# NOTICE

Fallout 4 Online is a fork of F4Multiplayer by Jolley71717 (GPL-3.0).

Upstream: https://github.com/Jolley71717/F4Multiplayer (commit 754ae482697b25498eea232753e0e80939e02270, version 0.29.9)

**This is a modified version.** Fallout 4 Online changed the files listed below, starting with v0.2.0. Everything
else is the upstream source as of that commit. All of the original LICENSE (GPL-3.0), EXCEPTIONS and credit files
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

You can see the exact changes with `git diff 754ae482 HEAD`. Each version is also tagged (`v0.3.1-online` to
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

## Changes after Fallout 4 Online v0.4.8: bot players

New: common/BotFollow.h and tests/BotFollowTests.cpp (a bot player stays with a player), tools/home-server/start-bot.cmd.
Changed: bot/main.cpp (--follow, --level, --character, --plugins-file, --load-order-of), common/Server.h and
common/Server.cpp (Options::botsFile: a bot's level stays out of the session's NPC level and legendary chance, and a
bot is not on the leaderboard or in an event's score), server/main.cpp (--bots-file), tests/ServerSessionTests.cpp,
tools/home-server/README.txt and tools/home-server/install-server.ps1.
