# Fallout 4 Online installer

`Fallout4Online-Setup.nsi` builds `Fallout4Online-Setup-v<version>.exe` with NSIS 3:

    makensis -DVERSION=0.4.2 -DPAYLOAD=<folder> Fallout4Online-Setup.nsi

`<folder>` holds what the player gets: `Fallout 4 Online.exe` (launcher/build.cmd), `MO2\` (portable Mod Organizer 2
with the "Fallout 4 Online" mod and profile, as in the Fallout 4 Online install), `Game\` (only a placeholder text file),
`tools\7za.exe` (7-Zip's standalone console version, LGPL, with its License.txt), `HOW TO PLAY.txt`, `LICENSE.txt`,
`NOTICE.md`, `SOURCE.txt` and `source\` (this source as a zip). `Fallout4Online.ico` sits beside `<folder>`.

The installer never contains Bethesda's game files, F4SE or the Address Library. After installing it starts the
launcher with `--setup`, which copies the player's own Steam Fallout 4 (found through the Steam library folders),
opens the two Nexus Mods pages and takes F4SE's and the Address Library's files out of the player's downloads.
