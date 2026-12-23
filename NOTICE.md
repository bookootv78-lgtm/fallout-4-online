# NOTICE

Fallout 4 Online is a fork of F4Multiplayer by Jolley71717 (GPL-3.0).

Upstream: https://github.com/Jolley71717/F4Multiplayer, merged up to commit 5339cd9189 (version 0.29.10 plus upstream's
fixes of 2026-12-09). The fork first branched from commit 754ae482697b25498eea232753e0e80939e02270 (version 0.29.9).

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

## Changes in Fallout 4 Online (next minor version): the chat box's channels

New: common/ChatChannels.h (party, clan, trade, whisper, announcement and event channels; what a typed "/p hello" asks for; whom a whisper is to), common/PartyInvite.h (the party invite's line, shared by the server and the game), tests/ChatChannelsTests.cpp, tests/PartyInviteTests.cpp.
Changed: common/Protocol.h (kChatTagged 236: a chat line on a channel, with who said it and for a whisper whom it is to), common/ChatCommands.h (an answer can be a line on a channel), common/Server.cpp (!p party talk, !t trade talk, !w whispers; !c and !say and the console's say go out on their channels), common/FormTranslate.h, src/net/Session.cpp, src/game/Online.*, src/game/ChatHud.*, src/game/ChatHudRules.h, src/game/ChatEdit.h, src/game/ChatNotices.h, src/game/UiPages.cpp, tests/ProtocolSamples.h.

## Changes in Fallout 4 Online (next minor version): what shows beside a name in chat

New: common/ChatBadges.h (a name with its player's level, title, clan tag and marks; each name's own color; the server's tag and title taken off the talk), tests/ChatBadgesTests.cpp.
Changed: common/Protocol.h (kPlayerBadges 237: a player's admin, wanted and looking-for-group flags with their clan tag and title), common/Server.cpp (tells every game when one changes, and a joiner of all; !lfg), common/FormTranslate.h, src/net/Session.cpp, src/game/Online.*, src/game/ChatHud.cpp, src/game/ChatHudRules.h, src/game/ChatSettings.h (/chat details, /chat tint), src/game/PlayersHud.cpp, src/game/PlayersHudRules.h, src/Config.h, src/ConfigRead.h, src/game/UiSettingsRows.h, dist/F4Multiplayer.ini, tests/ProtocolSamples.h.

## Changes in Fallout 4 Online (next minor version): the world's news in chat

New: common/ChatEvents.h (the kinds of news, the words a player turns each off by, the server's lines, a restart's warnings), tests/ChatEventsTests.cpp.
Changed: common/Server.cpp (says who joined and left, a level gained, a player going down, kill counts, a new first place on the leaderboard, a season starting or ending, a settlement taken; the console's restart <minutes | off> warns of a restart), src/game/Online.cpp (leaves out the kinds its player turned off), src/game/ChatSettings.h (/chat events), src/Config.h, src/ConfigRead.h, src/game/UiSettingsRows.h, dist/F4Multiplayer.ini.

## Changes in Fallout 4 Online (next minor version): keeping chat in order, and who is typing

New: common/ChatModeration.h (a timed mute's minutes, a player's report to the admins, their lines), tests/ChatModerationTests.cpp.
Changed: common/Protocol.h (kChatRemove 238: an admin took a player's lines out of chat; kChatTyping 239 and kChatTypingRelay 240: a player is typing), common/Server.cpp (!mute <n> <minutes>, a muted player is told so, !report, !reports, !del, typing passed on), common/FormTranslate.h, src/net/Session.cpp, src/game/Online.*, src/game/ChatHud.cpp, src/game/ChatHudRules.h (Report and an admin's Delete lines in a name's menu; who is typing under the talk), src/game/ChatEdit.h, src/game/UiPages.cpp, tests/ProtocolSamples.h, tests/sim/Sim.h.

## Changes in Fallout 4 Online: a friends list, a help panel, and lines that show an item or a place

New: src/game/ChatFriends.h (/friend, /unfriend, /friends, /item, /loc, /quest, /help; which news line is a friend coming or going), tests/ChatFriendsTests.cpp.
Changed: src/game/Online.cpp (the friends list, kept in F4Multiplayer_friends.txt beside the ini; a friend's join or leave is always shown), src/game/ChatHud.*, src/game/ChatHudRules.h (the help panel over the talk), src/game/Extras.cpp (/quest), src/game/ChatEdit.h.

## Changes in Fallout 4 Online (next minor version): speech bubbles, a quick-chat wheel, and the rest of the chat box

New: src/game/ChatBubbleRules.h, src/game/ChatBubbles.* (what a player said, over their head), src/game/ChatWheelRules.h, src/game/ChatWheel.* (eight ready lines in a ring, opened by a right click on the chat box or by a controller's two buttons), tests/ChatBubbleRulesTests.cpp, tests/ChatWheelRulesTests.cpp.
Changed: common/Protocol.h (kChatRemoveLine 241: an admin took one line out of chat), common/ChatModeration.h (a line's number, !del <n> <line>), common/ChatEvents.h and common/Server.cpp (the kill of a legendary enemy is news; !del of one line), common/FormTranslate.h, src/net/Session.cpp, src/game/Online.* (a shown item's weight and value; a shared place's distance and direction; one line taken out), src/game/ChatFriends.h, src/game/ChatHud.cpp, src/game/ChatHudRules.h (Delete this line; eight ready lines), src/game/ChatSettings.h (/chat bubbles), src/Config.h, src/ConfigRead.h, src/game/UiSettingsRows.h, src/main.cpp, src/game/Compass.cpp, dist/F4Multiplayer.ini (bChatBubbles, iPadChatButtons), the language files.
## Changes after Fallout 4 Online v0.4.8: bot players

New: common/BotFollow.h and tests/BotFollowTests.cpp (a bot player stays with a player), tools/home-server/start-bot.cmd.
Changed: bot/main.cpp (--follow, --level, --character, --plugins-file, --load-order-of), common/Server.h and
common/Server.cpp (Options::botsFile: a bot's level stays out of the session's NPC level and legendary chance, and a
bot is not on the leaderboard or in an event's score), server/main.cpp (--bots-file), tests/ServerSessionTests.cpp,
tools/home-server/README.txt and tools/home-server/install-server.ps1.
