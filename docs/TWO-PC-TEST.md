# Two-PC test checklist (Fallout 4 Online)

Do this with two PCs, each on its own Steam account, both running the **same** Fallout 4 Online version. It takes
about 45 minutes. Tick each box. When something fails, write down what you did and keep
`Documents\My Games\Fallout4\F4SE\F4Multiplayer.log` from **both** PCs (and the crash file, if there is one).

Who is who: **H** = host, **F** = friend.

## 1. Setup (F, from the friend package)
- [ ] The friend package unzips, "Copy my Steam Fallout 4" works, and the launcher says "Ready to play."
- [ ] F's normal Fallout 4 saves and settings are unchanged afterwards.

## 2. New character and fast start
- [ ] H: HOST with no saves. There's no intro, you're in Diamond City, and the screen isn't stuck black or white.
- [ ] H can't be hurt for 30 s. Character creation (looks, then name/S.P.E.C.I.A.L.) opens and finishes.
- [ ] The starter pack picker shows up. The pack's items are in your inventory, and it can't be picked a second time.
- [ ] You can save, quit and HOST again: the same character loads and no second starter pack is offered.

## 3. Hosting and joining
- [ ] H shows up in F's game list within about 30 s. F joins and is moved next to H.
- [ ] Both see each other with the right face, gear, name and health bar.
- [ ] F leaves and rejoins. H quits while F is still connected, and F's game survives it.

## 4. Playing together
- [ ] Walk, run and fast travel together. Enemies fight both players.
- [ ] Downed: H goes to 0 HP. F revives in 2 s and loses one stimpak. With no stimpak, the revive is refused.
- [ ] Enemies feel tougher with 2 players. Kills give both players XP.
- [ ] F8 ping, F7 teleport to friend, F6 player list and F9 photo mode all work.

## 5. Chat and commands
- [ ] Y chat works both ways. Sending 6 lines quickly gets limited.
- [ ] /stats, /quests, /bounty (you get caps when the target dies), /need /greed /pass, /challenge, /preset hard (host only), /photo.
- [ ] H mutes F: F's chat stops showing for H's side.

## 6. Trading (the risky one)
- [ ] F1 > Trade within 15 m: the request shows up and accept works.
- [ ] Trade stimpaks + caps both ways. Afterwards, counts on both sides are exactly right (nothing doubled or lost).
- [ ] Change an offer after confirming: both confirmations are cleared.
- [ ] Cancel mid-trade: everyone keeps their own items.
- [ ] Drop a stimpak from your offer before the swap: the trade fails cleanly and both sides get their items back.

## 7. Host controls and safety
- [ ] H kicks F, then bans F: F can't rejoin until unbanned.
- [ ] Note: right now **anyone** on Steam can join an open game. Decide if that's OK for your sessions.

## 8. Endurance
- [ ] Play for 60+ minutes together (combat, looting, a settlement, a quest) without a crash or desync.

Record: version ____, date ____, result: pass / fail, notes: ____________________
