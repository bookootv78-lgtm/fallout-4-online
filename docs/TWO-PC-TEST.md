# Two-PC test checklist (Fallout 4 Online)

Do this with two PCs, each on its own Steam account, both running the **same** Fallout 4 Online version. Both
players connect to the one Fallout 4 Online server (nobody hosts). It takes about 45 minutes. Tick each box. When
something fails, write down what you did and keep `Documents\My Games\Fallout4\F4SE\F4Multiplayer.log` from
**both** PCs (and the crash file, if there is one), plus `server.log` from the server PC if you can get it.

Who is who: **A** and **B** = the two players. **Server** = the always-on server PC.

## 1. Setup (on each PC, from the installer)
- [ ] The installer runs, setup finds Steam Fallout 4, copies it and collects the Nexus downloads.
- [ ] The player's normal Fallout 4 saves and settings are unchanged afterwards.
- [ ] The launcher has no Host, no game list and no "Change server": only the one server.

## 2. New character and fast start
- [ ] A: double-click the shortcut with no saves. The loading screen shows, no main menu, and you're in Diamond City
      on the server. The screen isn't stuck black or white.
- [ ] A can't be hurt for 30 s. Character creation (looks, then name/S.P.E.C.I.A.L.) opens and finishes.
- [ ] The starter pack shows up in your inventory, and no second pack is offered.
- [ ] Quit and start from the shortcut again: the same character loads on the server.

## 3. Both on the server
- [ ] B starts from the shortcut and is on the server within about a minute. Both see each other with the right face,
      gear, name and health bar.
- [ ] B quits and starts again: B is back on the server. If the connection drops, F1 > Join brings you back.
- [ ] F1 shows only "Join" the server: no Host, no server browser, no "Join by address".

## 4. Playing together
- [ ] Walk and run together. Enemies fight both players.
- [ ] No fast travel: the map's fast travel and F7 are refused with a "walk there" message.
- [ ] Downed: A goes to 0 HP. B revives in 2 s and loses one stimpak. With no stimpak, the revive is refused.
- [ ] Enemies feel tougher with 2 players. Kills give both players XP.
- [ ] F8 ping, F6 player list and F11 photo mode all work.

## 5. Chat and commands
- [ ] Y chat works both ways. Sending 6 lines quickly gets limited.
- [ ] /stats, /quests, /bounty (you get caps when the target dies), /need /greed /pass, /challenge, /photo.
- [ ] /preset says the server sets the rules (there are no presets to pick).
- [ ] !help, !me, !top, !events and !shield answer in chat.

## 6. Trading (the risky one)
- [ ] F1 > Trade within 15 m: the request shows up and accept works.
- [ ] Trade stimpaks + caps both ways. Afterwards, counts on both sides are exactly right (nothing doubled or lost).
- [ ] Change an offer after confirming: both confirmations are cleared.
- [ ] Cancel mid-trade: everyone keeps their own items.
- [ ] Drop a stimpak from your offer before the swap: the trade fails cleanly and both sides get their items back.

## 7. Admin and safety
- [ ] An admin (!login with the server's admin password) kicks B, then bans B: B can't rejoin until unbanned.
- [ ] Anyone with Fallout 4 Online can join the server. Admins handle trouble with !kick, !ban and !mute.

## 8. Endurance
- [ ] Play for 60+ minutes together (combat, looting, a quest) without a crash or desync.

Record: version ____, date ____, result: pass / fail, notes: ____________________
