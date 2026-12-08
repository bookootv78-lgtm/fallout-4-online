# NOTICE

Fallout 4 Online is a fork of F4Multiplayer by Jolley71717 (GPL-3.0).

Upstream: https://github.com/Jolley71717/F4Multiplayer (commit 754ae482697b25498eea232753e0e80939e02270, version 0.29.9)

Apart from this NOTICE file, this is an exact copy of the upstream source. All original
LICENSE (GPL-3.0), EXCEPTIONS and credit files are kept unchanged.

## Changes in Fallout 4 Online v0.2.0

The fork now carries its own additions; see "Fallout 4 Online additions" in README.md. The changed files are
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
