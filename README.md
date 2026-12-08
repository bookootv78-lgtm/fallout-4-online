# F4Multiplayer

Multiplayer mod for Fallout 4, built as an F4SE plugin using [CommonLibF4](https://github.com/libxse/commonlibf4).

**Status:** alpha. Four players (or more, if the host allows it) share one world, over Steam, or by a typed address on a LAN or VPN. Each player keeps their own save. Friends see each other with their own face, gear and name. NPC AI is shared between games, and enemies can fight any player. Deaths, loot, pickups, doors, locks and side quests are synced, and so is the main story unless the host gives each player their own. See [INSTALL](dist/INSTALL.md) to play and [DESIGN](docs/DESIGN.md) for how it works.

## How it's made

AI writes most of the code. Claude Code, Anthropic's coding agent, does the programming, and I run it the way I'd run any software project after more than 10 years as a software engineer. I decide what gets built, review the work and play it.

That doesn't mean it's thrown together. Every change goes through the same steps:

- A bug gets reproduced first, in two real copies of Fallout 4 playing together on two PCs.
- The fix goes on its own branch and pull request, and GitHub builds and tests it.
- About 4,000 automated tests run on every build. They include the real server with simulated players, and the loot rules run against a simulated game.
- Every pull request gets a separate code review before it merges, and any new commit means a new review.
- The same in-game test runs again to prove the fix. The test players walk, fight and open doors with real inputs. Nobody gets teleported to make a test pass.
- Releases go out as a test build first and have to pass a scripted run of the whole mod on both PCs, about 300 checks. Bigger releases also have to survive a 90-minute session.

All of it is public here: the code, every change and its review in the pull requests, and a [design document](docs/DESIGN.md) that explains how each part syncs and why. Over 700 changes have gone through this so far. If something breaks, the [bug form](https://github.com/Jolley71717/F4Multiplayer/issues/new/choose) is the quickest way to get it fixed. The Nexus page carries the same section.

## Playing together

- [What is shared](docs/SYNCED.md): a list, system by system, of what is the same in every player's game, what
  each player keeps for themselves, and what isn't shared yet.
- [How friends appear](dist/INSTALL.md#how-friends-appear): each friend is a stand-in in your game, with their own
  face and the gear from their own save. You can't loot, trade with or talk to a stand-in.
- [How your stories can differ](dist/INSTALL.md#how-your-stories-can-differ): what every game shares, what stays
  each player's, and the host's choice between one shared story and each player's own.
- [New characters and alternate starts](dist/INSTALL.md#new-characters-and-alternate-starts): the Vault 111 opening
  is played alone; alternate-start mods are untried.
- Friends may have other mods, or the same ones in another order: what comes from a mod only one player has is left out in the other games. The F1 menu's *Compare mods* page names the mods that differ.

Newest: 0.17 lets you build, run and defend settlements together and shares about 80% of the game's quests with the host's *More quests* switch on; 0.17.1 is its fix release. Notes for each version are in [dist](dist) (`RELEASE-<version>.md`).

## Next release

How far along each feature and fix for the next release is. Click the picture for the full tracker, with a page for each item.

<a href="https://jolley71717.github.io/F4Multiplayer/">
  <picture>
    <source media="(prefers-color-scheme: dark)" srcset="https://jolley71717.github.io/F4Multiplayer/tracker-dark.svg">
    <img alt="Next release progress: how many items are at each step from queued to shipped" src="https://jolley71717.github.io/F4Multiplayer/tracker-light.svg" width="840">
  </picture>
</a>

## Requirements

- Fallout 4 **1.11.240** (built and tested on the Steam version; without Steam you host and join by address, see [Playing without Steam](dist/INSTALL.md#playing-without-steam))
- [F4SE](https://f4se.silverlock.org/) 0.7.9
- [Address Library for F4SE Plugins](https://www.nexusmods.com/fallout4/mods/47327) (1.11.240 version)

## Building

Needs Visual Studio 2022 (Desktop development with C++), Git, and [xmake](https://xmake.io) 3.0+.

```bat
git clone --recurse-submodules https://github.com/Jolley71717/F4Multiplayer
cd F4Multiplayer
xmake config -m releasedbg
xmake build
```

The plugin is written to `build/windows/x64/releasedbg/F4Multiplayer.dll`, next to the standalone server `F4MPServer.exe` and the test bot `F4MPBot.exe`. Copy the plugin to `Data/F4SE/Plugins/`, or set `XSE_FO4_MODS_PATH` (mod manager mods folder) or `XSE_FO4_GAME_PATH` and run `xmake install`. xmake fetches ENet; CommonLibF4 is the submodule. The Steamworks SDK is not needed: the plugin calls the game's own `steam_api64.dll` through a few hand-declared functions (`src/steam/SteamApi.cpp`).

On a Mac, the server and the bot build natively, and the plugin and the tests build for Windows with clang-cl: see [docs/misc/MAC.md](docs/misc/MAC.md).

`tools/package.ps1` builds the release zip in `dist/out/` from a committed tree, after the unit tests pass. It refuses a zip that names the build machine or its user. `tools/promote.ps1` turns a release candidate that held into the release (docs/RELEASING.md).

Logs are written to `Documents/My Games/Fallout4/F4SE/F4Multiplayer.log` (the last three launches are
kept as `F4Multiplayer.1.log` to `.3.log`). They name other players as `player N` and Steam accounts by
a short alias, and mask IP addresses.

## Tests

```bat
xmake build -y
build\windows\x64\releasedbg\F4MPTests.exe
```

`xmake build` builds the unit tests with everything else: the protocol, the session server (a fake transport drives a real server) and the parts of the plugin that need no game. `tools/soak.ps1` runs the standalone server with five bots that join, leave, crash and rejoin. `tools/soak.ps1 -Abuse` floods it with made-up kills, loot, pickups and claims and a bot rejoining in a loop, and checks the limits hold without touching an honest player. `xmake config --analyze=y` turns on the MSVC code analyser for our sources.

## Bugs, ideas and pull requests

- Something broke: [report a bug](https://github.com/Jolley71717/F4Multiplayer/issues/new?template=bug_report.yml). The form asks for the version, host or joiner, how you were connected, your mod list, the steps, and the plugin log (`Documents\My Games\Fallout4\F4SE\F4Multiplayer.log`) plus, if the game crashed, the mod's own `F4Multiplayer-crash-<date>_<time>.txt` from the same folder and, if you have a crash logger such as Addictol or Buffout 4, its crash log too (with a logger the mod's report may not be written). The plugin log leaves names, Steam ids and addresses out; older builds' logs, crash logs and screenshots may not, so check those before attaching. Attach the files themselves: links to download, file-sharing or paste sites won't be opened.
- Something you want: [propose an idea](https://github.com/Jolley71717/F4Multiplayer/issues/new?template=idea.yml).
- Help getting a session going: the [Nexus page's posts](https://www.nexusmods.com/fallout4/mods/109812?tab=posts).
- A change: see [CONTRIBUTING.md](CONTRIBUTING.md) for building, tests, style, the protocol version rule and the no-personal-data rule. The maintainer reviews every pull request.

## Roadmap

See [docs/ROADMAP.md](docs/ROADMAP.md). Not yet: building together at a friend's settlement that isn't the host's (at the host's, friends build, wire, scrap and store the host's pieces), and the radiant quests whose enemies are made on the spot (the Castle's defense, the refugees and High Ground). Misc quests are shared with the host's *More quests* switch, and escort, rescue and kill jobs are shared. Random attacks on the host's settlements are the host's: a friend's game never runs its own there. Preston's defense jobs are shared from the host only: a friend's game that takes the host's job holds back an attack of its own, and a friend's own job stays theirs.

## License

GPL-3.0-or-later with the Modding and Linking exceptions; see [LICENSE](LICENSE) and [EXCEPTIONS](EXCEPTIONS).

Fallout 4 is a trademark of Bethesda Softworks LLC. F4Multiplayer is a free fan-made mod, not affiliated with or endorsed by Bethesda Softworks or ZeniMax Media.

## Fallout 4 Online additions (v0.2.0)

Fallout 4 Online is a co-op, PvE-focused fork of F4Multiplayer (GPL-3.0). It is built on F4Multiplayer 0.29.9 and keeps
that protocol version, so its players can still join each other. These additions only work between Fallout 4 Online
players. An upstream F4Multiplayer client ignores the new messages.

- **Text chat.** Press **Y** (`iKeyChat` in F4Multiplayer.ini, which you can rebind on the menu's Keybinds page) or
  choose **Chat** on the F1 menu. Type a line and press Enter to send it. The server passes it on to every player and
  each line shows on the HUD as "Name: text", then fades. The chat box shows the last lines. The server limits each
  player to 5 lines per 10 seconds and 160 characters per line, and drops `<` and `>`. A host can mute a player's chat
  and voice for the session under Host controls > players > Mute.
- **Trading.** Choose **Trade** on the F1 menu, then pick a player within about 15 m. They get a HUD note and a
  "Trade request from ..." row on their menu, where they can accept or decline. Each side offers aid, ammo and junk/misc
  items from the base game and DLC (bobbleheads, magazines, weapons and armor are excluded), plus caps (+10, +100 and
  +1000 steps). Changing an offer clears both confirmations. When both players confirm, the server does a two-phase
  swap: it first asks each game to take its own offer out, re-checking the counts. Only if both succeed does it give each
  side the other's offer. If either side comes up short, each side gets its own offer back, so nothing is duplicated or
  lost. If the server sends no word within 30 s, the client gives its own offer back too. Either player can cancel at
  any time before the swap.
- **Server browser.** Go to F1 > Join > **Server browser**. It lists public Fallout 4 Online sessions from Steam
  matchmaking lobbies, showing the name, players/max and a [password] tag, with Refresh and Join. A host lists their
  session with `bPublicLobby = true` and an optional `sLobbyName`. Join by IP address is still on the same page.
- **Branding.** The menu is titled "Fallout 4 Online". The About page shows the fork credit and an optional community
  invite from `sDiscordInvite`.
- **Texts.** The new texts are English only for now (dist/lang/en.txt and en-gb.txt). Other languages fall back to
  English for them.

## Fallout 4 Online v0.3.0: launcher and online-only play

- **launcher/** contains "Fallout 4 Online.exe", a WinForms app for .NET Framework 4.8. Build it with `launcher\build.cmd`,
  which uses the C# compiler that ships with Windows. The launcher sits beside `Game\` (a Fallout 4 copy with F4SE)
  and `MO2\` (a portable Mod Organizer 2 with the profile "Fallout 4 Online"). It keeps a player name and offers
  **Host Game** (public by default, with an optional name and password), **Join Friend** (a join code or an IP
  address), **Browse Games** and **Play**. It writes the mod's ini in `MO2\overwrite\F4SE\Plugins` and starts the
  game through MO2's F4SE entry. Before each launch it also points MO2 at its own folder and limits the profile to
  the online mod and the Address Library.
- **bOnlineOnly** (the launcher turns it on): about 5 s after the player is in the world, the mod shows
  "press F1 for the multiplayer menu - Y to chat". It then hosts (bHost, as upstream), joins the Steam lobby given
  by **sJoinCode**, or opens the server browser (**bOpenBrowser**).
- **Join codes** (common/JoinCode.h): a host's Steam lobby id in Crockford base 32, for example `7K2Q-9XA`. A host
  sees theirs on the HUD and the F1 main page. The game writes it to `F4SE\Plugins\F4Multiplayer_JoinCode.txt`,
  and the launcher shows it there with a Copy button. Joins go through Steam's relay, so nobody needs port
  forwarding.
- See launcher/HOW TO PLAY.txt for setting up a friend.

## Fallout 4 Online v0.3.1: every game open

Every hosted game is always a public Steam lobby, with no password and no join codes, so anyone can join anyone.
- **Passwords and locks:** sPassword and bPublicLobby are ignored. The hosted server always starts with no password.
  The F1 Host controls and Settings pages no longer show the lock or password rows, so the host can't set either
  there. Internally the server still accepts lock and password commands, but nothing in the menus sends them. Kick, ban and mute stay.
- **Join codes:** no longer shown on the HUD or the F1 menu, and sJoinCode is no longer used.
- **Launcher:** it now has HOST GAME (always public, with an optional game name), JOIN A GAME (which opens the game
  list in the game) and PLAY.
