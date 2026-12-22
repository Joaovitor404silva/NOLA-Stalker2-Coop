# NOLA: Changelog

[← Back to the overview](README.md)

## v1.6.8 (2026-12-22)

For STALKER 2 Steam build 27465765 (same game build as v1.6.7). Every player in the session must use the same version: update everyone to v1.6.8.

Previous version: v1.6.7.

### Fixed
- **Saves made on the new game patch:** the 2026-12-21 patch writes a new save version that v1.6.7 did not know. Merging the host's world into a joiner's save, and cleaning leftover co-op bodies out of saves, silently did nothing. Both work again.
- **NPCs disappearing when the host goes indoors:** the game keeps fewer NPCs around a player who is inside a building, and NOLA used the host's value for everyone. Joiners who stay outside now keep their NPCs. In our test a joiner outside the Zalissya bar went from 11 of 37 NPCs to 39 of 39.
- **Extra NPCs near a joiner:** NPCs asked for while the joiner was indoors could turn up later as duplicates.
- **Joiner crash on load or reload** when a door changed just as the joiner's world appeared.
- **Boxes that stayed locked:** looking at a box could keep the other player out for minutes. It now frees after about 4 seconds.
- **Lost items** when both players opened the same box, and some dropped-item errors.
- **Doors and switches:** closed doors opening again by themselves, and a quick switch-back being ignored.
- **Quest rewards** that arrived during a loading screen were lost.
- **NPCs on the joiner's screen:** some stood 3 to 6 m away from their real place, and an NPC stopped following the host while the joiner aimed at it.
- **Shots and hits:** the partner's shots could go missing in big fights, and one of two hits at the same moment could be lost.
- **Partner seen from far away:** now lies down when downed, and wears the right armor when they join from far away.
- **Down, sleep and session:** an old death could kill you after a load, sleep requests were ignored when the PC clocks differed, and some host settings stayed on after the host left.
- **Grenades** thrown by the partner were sometimes not shown.

### Changed
- **Faster:** the item check that ran all the time took over 5 ms on each pass; it now takes about 0.1 ms, on host and joiner.
- **Updating keeps your settings:** from this version on, `install.bat` keeps the settings you changed in `flags.txt` and saves the old file as `flags_previous.txt`. **When you update from v1.6.7 or older the settings go back to the defaults once:** copy your changes from `flags_previous.txt`.

### Notes
- Tested live with 2 players. Three or more players were not tested for this version.
- A joiner whose save is from before the 2026-12-21 game patch gets no world merge on the first join. It works after that joiner has saved once.
- If both players use the same lamp or door at the same instant, it can end up different on the two PCs. Use it again to line it up.
- With 3 or more players, two joiners who take the same shared-stash item at the same instant can both keep it.
- Some wandering traders cannot trade with a joiner.

### Install
Unzip `NOLA-Auto.zip` on every PC and run `install.bat`, or follow `MANUAL_INSTALL.md` in `NOLA-Manual.zip`. Installing over v1.6.7 is fine: the installer undoes the old install first, then installs the new one.

## v1.6.7 (2026-12-21)

For STALKER 2 Steam build 27465765, the game patch released on 2026-12-21. Every player in the session must use the same version: update everyone to v1.6.7.

Previous version: v1.6.6.

### Changed
- **Works on the new game patch:** the 2026-12-21 STALKER 2 update (Steam build 27465765) moved the game code NOLA hooks into. v1.6.6 checks the game build at start and turns itself off on this patch, so co-op did not start. v1.6.7 is v1.6.6 moved to the new build, with no gameplay changes.
- **UE4SS signature:** one of the UE4SS signature files that NOLA ships (`ProcessLocalScriptFunction.lua`) no longer matched the new game, and UE4SS stopped with an error at start. The package has the new signature.

### Notes
- v1.6.7 is for the new game patch only. On the older build (27328483), NOLA v1.6.7 turns itself off at start, as v1.6.6 does on the new one. Keep the game updated on every PC.
- Our test on the new build: host and joiner both load into the world and connect, every hook NOLA uses installs on both PCs, and the automatic co-op checks pass. We did not replay every quest or every fight on the new patch. If something that worked in v1.6.6 broke, open an issue with your log.

### Install
Unzip `NOLA-Auto.zip` on every PC and run `install.bat`, or follow `MANUAL_INSTALL.md` in `NOLA-Manual.zip`. Installing over v1.6.6 is fine: the installer undoes the old install first, then installs the new one.

## v1.6.6 (2026-12-21)

For STALKER 2 Steam build 27328483 (same game build as v1.6.5). Every player in the session must use the same version: update everyone to v1.6.6.

Previous version: v1.6.5.

Most of this version comes from two contributors: **MaksimsKu** (crash, menu music, quest marker, head shots, Steam joins) and **hmaiviet** (anomalies). Thank you both.

### Fixed
- **Joiner crash after some minutes of play:** a random crash on the joiner's PC (access violation while the HUD checked if an NPC is hostile) is fixed ([issue #136](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/136)).
- **Anomalies set off by a bolt or by walking in:** the discharge now plays on the other player's PC too, in both directions ([issue #112](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/112)). Tested on expulsion anomalies; other anomaly types use the same code but were not tested one by one.
- **Joiner's head shots counted as body hits:** the host now gets the aim from the moment of the shot, not up to 0.1 s later after recoil. In our test a joiner's head shot was applied on the host as a head hit.
- **Quest "Like a Moth to the Flame":** the map marker of a psi-antenna the joiner destroyed is now removed on the joiner's map. Not covered: an antenna that only the host destroyed.
- **Menu music that kept playing for the joiner:** after joining, the joiner now gets the game's own "press any button" prompt, like the host. That key press is what stops the menu music.

### Changed
- **Joining over Steam:** the host now sends the world to a joiner at a steady pace (about 275 KB/s) instead of all at once. This is meant to fix "signal lost" right after joining and "Disconnected from the host" after a host save over Steam. **Joining takes about 20 s longer**, on LAN too. We tested the pacing on LAN only, not over the Steam relay. `sxrate=0` in the host's `C:\nola_bridge\flags.txt` brings the old behaviour back.

### Notes
- A mutant standing on a trader's spot is no longer treated as that trader (a report had a joiner hit by a Snork they could not see attack). This is in v1.6.6 but our test could not confirm it in game.
- The joiner's menu music fix was checked by the prompt and the key press, not by ear. If the music still plays for you, tell us.
- Each fix has a flag that turns it off in `C:\nola_bridge\flags.txt`: `shotfire=0`, `qmarkbr=0`, `lsclkey=0`, `sxrate=0`.

### Install
Unzip `NOLA-Auto.zip` on every PC and run `install.bat`, or follow `MANUAL_INSTALL.md` in `NOLA-Manual.zip`. Installing over v1.6.5 is fine: the installer undoes the old install first, then installs the new one.

## v1.6.5 (2026-12-17)

For STALKER 2 Steam build 27328483 (same game build as v1.6.4). Every player in the session must use the same version: update everyone to v1.6.5.

Previous version: v1.6.4.

### New (experimental, off by default)
- **Livelier Zone:** camps now and then send part of their people out to a new target, and every few minutes one of the game's own squads takes a route that passes near each player, joiners included. Nothing extra is spawned. The host turns it on with `alifelife=1` in `C:\nola_bridge\flags.txt` and back to the normal A-Life with `alifelife=0`; this works while playing and on the same save. **Experimental, tested with 2 players only.**
  - A passing squad can fight and kill other NPCs, **and that can include main quest NPCs**. NOLA never sends a quest NPC away, but keep a save from before you turn it on.
  - The visitors are small groups (2 to 4 NPCs) and can die at an enemy camp on the way, so some places stay quiet.

### Fixed
- **Partner mark on the compass:** the other player's mark is visible beyond 30 m again. The December game update had moved the code behind it, so the mark disappeared past 30 m in v1.6.3 and v1.6.4 ([issue #22](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/22)).
- **NPCs around a joiner who is far from the host:** they no longer flicker or disappear. Up to 130 active NPCs are now kept near the players (`alifecap=130`); the game's own spawn limit is unchanged, and random ambushes stayed the same size in our test.

### Notes
- The double A-Life bubble stays experimental and only for 2 players: `bubble2=0` in `C:\nola_bridge\flags.txt` turns it off, `bubble2=1` turns it back on.
- Not tested yet with the livelier Zone: 3 to 5 players, later story quests and DLC quests. If something goes wrong, set `alifelife=0` and send us your `UE4SS.log`.

### Install
Unzip `NOLA-Auto.zip` on every PC and run `install.bat`, or follow `MANUAL_INSTALL.md` in `NOLA-Manual.zip`. Installing over v1.6.4 is fine: the installer undoes the old install first, then installs the new one.

## v1.6.4 (2026-12-16)

For STALKER 2 Steam build 27328483 (same game build as v1.6.3). Every player in the session must use the same version: update everyone to v1.6.4.

Previous version: v1.6.3.

### New (experimental)
- **Double A-Life bubble:** the host now keeps the world and the A-Life running around each player, so the two players can split up and play far apart; the distance leash and the fast-travel follow are off while it runs. **Experimental, and only for 2 players:** when a third player joins it turns itself off (one bubble around the host, leash back) and it turns on again when the session is back to 2 players. It is on by default; set `bubble2=0` in `C:\nola_bridge\flags.txt` to turn it off (`bubble2=1` turns it back on).

### Fixed
- **Burer against the joiner:** the Burer's close-range push now knocks the joiner down, and its thrown objects hurt the joiner ([issue #120](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/120)). The disarm is still open: the game does not cast it at the joiner.
- **Corpses after a rejoin:** a joiner who quits and comes back sees the same corpses as the host, in the same places, with no duplicates; mutant corpses (bloodsuckers and others) are now moved to the host's spot too (on a steep slope one can still slide 2-3 m) ([issue #88](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/88)).
- **Gun picked up by the other player:** a gun dropped by the joiner and picked up by the host (into the hands or a weapon slot) disappears for the joiner and is not spawned again, so it can no longer be duplicated ([issue #119](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/119)). Thanks to hmaiviet.
- **Far-away player body:** the stand-in body shown for a player far away is built without cloth physics, which removes a crash path found while testing on the current game build.

### Notes
- Thanks to hmaiviet for two contributions in this version: the gun pickup fix above, and the guest bolt when the host skipped the prologue ([issue #113](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/113)): the host's bolt is now read correctly in game; the guest side is covered by tests but was not tried with a fresh character yet.
- Crash reports: NOLA now writes the place of a game crash into `UE4SS.log`. If the game crashes, please attach that log to your report ([issue #110](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/110), [issue #105](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/105)).
- Tried and not reproduced in testing, still open with more logging: freezes and invisible enemies in the Duga fight ([issue #94](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/94)), the stash take race ([issue #93](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/93)), the Slag Heap radiation field ([issue #91](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/91)) and anomaly damage for the guest ([issue #58](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/58)).

### Install
Unzip `NOLA-Auto.zip` on every PC and run `install.bat`, or follow `MANUAL_INSTALL.md` in `NOLA-Manual.zip`. Installing over v1.6.3 is fine: the installer undoes the old install first, then installs the new one.

## v1.6.3 (2026-12-15)

For the latest STALKER 2 game update (Steam build 27328483). Every player in the session must use the same version: update everyone to v1.6.3.

Previous version: v1.6.2. v1.6.2 does not run on the updated game: it detects the new build, shows a message and leaves the game unmodded.

### Game update
- **Works on the updated game:** NOLA is ported to Steam build 27328483. On start it checks the game build and turns itself off with a message if the game does not match, so a future game update cannot crash a session.

### Fixed
- **Host dialogue for the joiner:** the joiner now sees the lines of the host's NPC conversations as subtitles (dialog window and job talk) within 30 m ([issue #40](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/40)).
- **Technician Khors during an emission:** Khors stays put and the joiner's upgrade menu stays open through the whole emission ([issue #71](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/71)).
- **Detected alert for the joiner:** enemies hunting the joiner now trigger the detected alert and the red band under the compass on the joiner's screen ([issue #87](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/87)).
- **Dog collars:** a collar looted by the other player no longer leaves its loot marker and beep on this PC ([issue #89](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/89)).
- **Floating black mask:** a joiner's body keeps its face after a death and reload, with no mask floating above it ([issue #97](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/97)).
- **Other players in cutscenes:** the other players are hidden while you watch a cutscene ([issue #111](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/111)).
- **Breakable ammo boxes:** a box broken by one player while the other is far away is broken for the other player too when they arrive, with no second loot ([issue #122](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/122)).
- **Zombies:** zombie knockdowns follow the game's rules on both PCs, killed zombies fall for everyone, and the joiner's head shots and knife kills finish them for good ([issue #77](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/77), [issue #101](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/101), [issue #102](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/102)).
- **Psy effect after leaving the area:** a psy field effect left behind is removed, and a revive starts the psy bar from 0 ([issue #73](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/73)).
- **Burer shield:** the joiner sees the Burer's telekinetic shield come and go with the host's ([issue #120](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/120), shield part only).

### Notes and known issues
- Thanks to hmaiviet for two contributions in this version: drops taken straight off a gear slot are sent to the host ([issue #118](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/118), not yet confirmed in game), and groundwork for giving the guest a bolt when the host skipped the prologue ([issue #113](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/113), still open: it does not take effect in game yet).
- Still open: the Burer's disarm, push and thrown objects ([issue #120](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/120)), the weaker Slag Heap radiation field in co-op ([issue #91](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/91), now logged for diagnosis), the stash take race ([issue #93](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/93)) and anomaly damage for the guest ([issue #58](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/58)).
- Known issue: a joiner crash reported in 3-player sessions after a host gear change ([issue #110](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/110)) is still being investigated.

## v1.6.2 (2026-12-14)

For STALKER 2 patch 2.1 (Steam build 26123434). Every player in the session must use the same version: update everyone to v1.6.2.

Previous version: v1.6.1.

### Fixed
- **Joining from another save no longer copies the host's gear:** a joiner who enters the host's world from a different campaign now starts with the co-op starter kit (pistol, ammo, bandages, medkits, detector) instead of a copy of the host's weapons and armour. Quest items and money are kept ([issue #96](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/96)).
- **Stash items placed by a joiner:** items a joiner puts in the shared stash are no longer deleted the next time the stash is opened ([issue #114](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/114)). Thanks to hmaiviet.
- **Stuck in the stash after the host travels:** if the host fast travels while the joiner has a stash or container open, the joiner follows once the container is closed instead of getting stuck in the stash pose ([issue #99](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/99)).
- **Butchering the same mutant:** only one player can cut parts from a mutant at a time, so two players butchering together no longer get stuck or cut it twice ([issue #100](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/100)).
- **Dialogue choice lock:** the joiner is no longer locked in the dialogue choice menu when the host talks to quest NPCs, even when the joiner is not looking at the scene ([issue #115](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/115)).
- **Subtle Matter wake-up scene:** the joiner gets up with the host after the wake-up scene instead of staying on the floor ([issue #116](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/116)).
- **Escape from the Cage:** the joiner's blackout clears with the host's, and the joiner is disarmed like the host ([issue #117](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/117)).
- **Invisible NPCs on the joiner:** an NPC or mutant that is alive on the host but died on the joiner's side is shown again for the joiner ([issue #98](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/98), [issue #121](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/121)).
- **F8 on the guest:** quick load (F8) is blocked for the guest, because it loaded an old character and replaced the guest's current gear ([issue #123](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/123)).
- **Joiner crash near some doors:** fixed a joiner crash caused by doors that were not yet placed in the world.

### Notes and known issues
- Joiners going down in the Waste Processing Station underground ([issue #103](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/103)) came from v1.6.0 damage and is already fixed in v1.6.1.
- Known issue: a joiner crash reported in 3-player sessions after a host gear change ([issue #110](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/110)) is still being investigated.

## v1.6.1 (2026-12-09)

For STALKER 2 patch 2.1 (Steam build 26123434). Every player in the session must use this version: v1.6.0 and v1.6.1 cannot play together (the save and sync formats changed).

Previous version: v1.6.0.

### New
- **Joiners take damage:** NPCs and mutants now hurt joiners, with the game's own armor, bleeding and bone multipliers, for every joiner in a 3-4 player session ([issue #104](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/104)). Friendly NPCs fighting beside a joiner do not hit them. Set `natdmg=0` in `flags.txt` to turn it off.
- **Anomaly and grenade sync:** anomaly discharges set off by a bolt, a grenade or a player walking in now play for every player, and grenades thrown by one player explode for the others ([issue #112](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/112)).
- **Team marks:** each co-op player wears a colored arm band and head band so you can tell players from NPCs at a glance ([issue #85](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/85)). Thanks to MaksimsKu. Each player can opt out.
- **Faster sync everywhere:** the other player is drawn about twice as close to real time while walking (about 110 ms instead of 200-290 ms in our tests), with smaller position errors and no snapping ([issue #107](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/107)). Hits and friendly fire are sent every frame instead of 10 times a second; NPCs follow the host with less than half the delay and turn faster; doors, thrown items, moving anomalies, NPC voices and corpse loot update sooner. The network now runs at a steady 60 Hz, reacts the moment a packet arrives, and Steam can connect the PCs directly when possible.

### Fixed
- **Icarus vendors:** guests can talk to and trade with the Icarus vendors, including vendors that only exist in the host's world ([issue #124](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/124)). Thanks to Eena07.
- **Vendors on the joiner:** vendors such as Sidorovich are the same NPC for both players, sit in their chair instead of floating over it, and no longer snap back and forth.
- **Looted containers after loading a save:** loading a save restores which containers were looted at that point, so a container looted after the save is full again ([issue #106](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/106)).
- **Shared stash opened by the joiner first:** the stash stays shared, and what the joiner takes is gone for the host too.
- **Host crash on load:** fixed a host crash (stack overflow) while loading some saves.

### Known issues
- Vendor trades are local: each player buys and sells with their own money against their own copy of the vendor stock.
- Not tested live yet: the team mark opt-out, both players at one vendor at the same time, and 3-4 player sessions (covered by offline tests only).

## v1.6.0 (2026-11-27)

For STALKER 2 patch 2.1 (Steam build 26123434). Every player in the session must use this version.

Previous version: v1.5.2.

### New
- **Shared map pins:** player map markers placed on one PC now appear on the other players' maps ([issue #90](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/90)). Thanks to hmaiviet.
- **NPC sync overhaul:** story NPC and vendor copies now match the host look without local-only duplicate corpses, plus synced combat stances, hit reactions, short montage holds, hand-socket held props, 30/60 Hz bridge IO, and an O(1) object check to remove frame stalls.

### Fixed
- **Joiner hitboxes:** joiner shots now trace against the NPC's actual mesh and bones instead of a 45 cm cylinder, eliminating hits when aiming beside an NPC and applying accurate head/limb damage multipliers.
- **Quest pickups:** protected Warlock's rifle and the Emitter for native quest pickup ([issue #92](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/92)), and made relayed quest pickups wait for host item grants before advancing. Thanks to dreadnaughtgaming.
- **Dialogues:** kept the Varta Bravo Team Commander dialogue on the host ([issue #74](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/74)) and recovered guest dialogue answers if the follower view stays open. Thanks to dreadnaughtgaming.
- **Corpses & mutants:** stopped lingering aggro audio on dead mutant copies ([issue #72](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/72)) and restored synced corpses cleanly when guests leave and return to the area. Thanks to dreadnaughtgaming.
- **Chest throw duplication:** throwing an item out of a shared chest no longer duplicates it back into the chest on the next open ([issue #70](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/70)). Thanks to hmaiviet.
- **Distant player avatars:** preserved mesh visibility on distant player avatars so far-away joiners no longer show a grey dummy head ([issue #75](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/75)). Thanks to dreadnaughtgaming.
- **Solo play:** paused co-op item synchronization during solo play so single-player stashes and world items are untouched ([issue #83](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/83)). Thanks to dreadnaughtgaming.
- **Host loading screen & music loop:** kept the host loading-screen confirmation prompt by default, fixing the main menu music looping during gameplay ([issue #86](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/86)). Thanks to dreadnaughtgaming.
- **Installer:** avoided restoring an older NOLA install during uninstall ([issue #82](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/82)). Thanks to dreadnaughtgaming.

## v1.5.2 (2026-11-21)

Revive and sync fixes. Same game build as v1.5.1 (Update 2.1, Steam build 26123434). Every player must install the same version: v1.5.2 does not connect to older versions.

### Fixed
- **Revive medkit:** a medkit is no longer wasted when the rescuer moves after pressing F. If the rescuer was close enough when they started, the revive goes through even if they step away during the medkit animation ([issue #78](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/78)). Thanks to dreadnaughtgaming ([PR #79](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/pull/79)).
- **Downed players** no longer take damage: while waiting for a revive, and for a moment after getting up, enemy hits, anomalies and hazards no longer hurt you or wear down your gear, so there is no death loop right after a revive ([issue #76](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/76)). Bleeding out, or everyone going down, still ends the game as before. Thanks to dreadnaughtgaming ([PR #80](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/pull/80)).
- **NPCs in cover** now stand where the host sees them, instead of a few metres off for the guest ([issue #68](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/68)).

### New
- **Version check:** NOLA refuses to connect PCs running different NOLA versions and shows "Your radios are on different frequencies: install the same NOLA version on every PC!". Mixed versions caused many recent desync reports.

## v1.5.1 (2026-11-17)

A big fix update for reported issues. Same game build as v1.5.0 (Update 2.1, Steam build 26123434). Every player must install the same version.

### Fixed
- **Radiation after a load:** a guest no longer takes the host's radiation, hunger, thirst and sleep when the host loads a save; each player keeps their own ([issue #23](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/23)).
- **Moving anomalies** such as fire balls are now in the same place for every player ([issue #25](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/25)).
- **Guest look:** a guest wearing armour keeps the same suit after a long teleport or when far away, and changing armour shows the new suit to the others ([issue #36](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/36)).
- **Personal stash:** items a guest takes out or puts in now leave or reach the host's stash too, with no ghost items ([issue #42](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/42)).
- **Guest saves:** after an auto-reconnect the guest keeps their own inventory ([issue #48](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/48)); after a host quick-load the guest gets their own matching save ([issue #54](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/54)); loading an earlier save brings back the guest's inventory from that save ([issue #53](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/53)).
- **Dropped items** no longer multiply after save and load, and an item dropped after a save is gone when that save is loaded ([issue #49](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/49)). Items the host drops near a guest are no longer dragged around.
- **AI:** NPCs and mutants no longer freeze for a guest on a slow connection, and mutants attack a guest far from the host, up to the game's A-Life range of about 100 m ([issue #50](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/50)).
- **Guest shots** now hit running mutants and NPCs ([issue #55](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/55)).
- **NPC voices:** a guest no longer hears the same line twice, and a line the host skips also stops for the guest ([issue #51](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/51)).
- **Blowouts** start and end together for host and guest, also after the guest reloads during one ([issue #52](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/52)).
- **Picking up:** items on the ground stay still while a player takes them, and a sprinting guest no longer looks like they slide at high speed ([issue #56](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/56)).
- **Loot X mark** on a corpse disappears for the guest once the host has emptied it ([issue #57](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/57)).
- **Radiation revive:** a player downed by radiation no longer dies again right after being revived ([issue #59](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/59)).
- **Story scenes:** when the host's cutscene dialogue ends (for example Richter on the crane at the Slag Heap), the guest's copy closes too ([issue #60](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/60)).

### New
- The session log records whether each anomaly a player walks into hurt them, to help with reports like [issue #58](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/58).

### Known issues
- When the host talks to the bartender who calls you over in the first area, the guest does not see that dialogue ([issue #40](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/40)).
- Mutants farther than about 100 m from the host do not attack a guest: the game only runs AI that close to the host.

## v1.5.0 (2026-11-14)

A feature and fix update. Same game build as v1.4.2 (Update 2.1, Steam build 26123434). Every player must install the same version.

### Fixed
- **Guest crash** after travelling far across the map and back.
- **Frozen AI:** AI could stay frozen when a player went back to their own game after playing as a guest, if turning the game's AI back on failed once. It now keeps trying until the AI is back (related to [issue #41](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/41); [pull request #45](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/pull/45) by dreadnaughtgaming).
- **Story dialogues:** when the host is in a story dialogue, the guest's copy of it now shows the answers the host picks and closes when the host's closes. The guest's copy no longer takes over the dialogue or hides the host's answer menu.
- **Mutant in human clothes:** guests could see a mutant wearing human clothes (or a human with a mutant's body) when the host's game reused an NPC slot.
- **Dropped items:** an item dropped by the host could come back twice for a guest who walked away and returned, and a dropped item that disappeared next to a player (without being picked up) was lost for everyone. Both fixed.
- **Dropped artefacts** now show up for the other players.
- **PDA notes** added by host-only quest steps now reach the guests.

### New
- **Physics objects move on every PC:** props pushed, thrown or knocked over by a player, an explosion or a Poltergeist now land in the same place for everyone, and objects held by a Poltergeist float on every PC.

### Tests
- Regression test for the guest roster slot fix that shipped in v1.4.2 ([pull request #46](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/pull/46) by dreadnaughtgaming).

### Known issues
- A vendor can stand a few metres from where the host sees them, and can be out of place after the guest reloads a save in the middle of a session.
- When the host talks to the bartender who calls you over in the first area, the guest does not see that dialogue ([issue #40](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/40)).

## v1.4.2 (2026-11-11)

A fix update. Same game build as v1.4.1 (Update 2.1, Steam build 26123434). Every player must install the same version.

### Fixed
- **Steam join:** a guest who accepted a Steam invite (or used Join co-op) waited about 20 seconds on the loading screen and went back to the main menu. The guest now connects.
- **Hamster in Zalissya:** guests can talk to him and buy from him again ([issue #32](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/32)). The same fix applies to other calm NPCs whose dialogue did not open for the guest.
- **Guest crash** when a different campaign was loaded while already in the world.
- **Faceless player copies after a teleport:** after a downed player moved beside a teammate (HOME) or any long teleport, one or two faceless copies of a player could stay standing at the destination. They are now removed, for the host and the guests.

### Known issues
- A vendor can stand a few metres from where the host sees them, and can be out of place after the guest reloads a save in the middle of a session.

## v1.4.1 (2026-11-11)

Smoother NPCs for guests, a report key, and old co-op saves back after an update. Same game build as v1.3.2 (Update 2.1, Steam build 26123434). Every player must install the same version. Includes everything from the v1.4.0-beta.1 test build ([pull request #39](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/pull/39) by dreadnaughtgaming).

### Fixed
- **NPCs freezing, sliding and teleporting for guests:** the host sent each world update as one large packet that some routers, VPNs and mobile connections drop. Updates now travel as small packets and a lost one is repaired without a resend, every received update is used, and the smoothing of NPC movement adapts to the connection. Tested at 120-200 ms with packet loss.
- **NPCs invisible for a guest when the players are far apart:** far-away NPCs no longer block the ones near you from appearing.
- **An NPC the guest's game could not move was teleported many times a second:** it is retried at longer intervals instead.
- **Old co-op saves missing after an update:** since v1.3.1 co-op games are saved in their own folder (`SaveGamesNOLA`), so campaigns saved with older versions did not show in co-op. The first time you open co-op and its save folder is empty, NOLA copies your saves into it once. Your normal saves are not changed. `csaveseed=0` turns this off.
- **Revive medkit:** it is taken only when the revive request goes out, holding F no longer uses a second one, and a rejected revive gives the medkit back.
- **Trade screen for guests:** guests can open the trade screen at vendors and technicians in more cases, and a failed trade request brings the dialogue answers back (related to [issue #32](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/32)).
- Story NPCs whose interaction was paused get it back even when the first try fails; a door lock the game refuses is retried; broken, oversized or old network packets are dropped safely; leftover main menu refreshes no longer run in the world.

### New
- **Report key Ctrl+F10:** when something goes wrong, press Ctrl+F10. NOLA writes one file to `C:\nola_bridge\reports\`, shows its name on screen, and adds what happens in the next 20 seconds. Send us that file.
- **Session log:** NOLA keeps a log of each session in `C:\nola_bridge\logs\` (the last 5 sessions). After a crash, send the newest one before you start the game again.
- **Privacy:** IP addresses, Steam IDs, your Windows user folder, PC names and player names are masked in both files. Nothing is sent anywhere by itself.
- **No bleed-out timer:** a downed player stays down until a teammate revives them with F + a medkit. If every player is down, the team restarts from the host's last save. The host can bring back a timer with `downsecs` (for example `downsecs=30`).
- **Hold HOME for 5 seconds while down** to move beside the nearest standing teammate (you still need a revive).
- **"<name> is down!"** is shown to the other players.

### Known issues
- A vendor can stand a few metres from where the host sees them, and can be out of place after the guest reloads a save in the middle of a session.

## v1.3.2 (2026-11-04)

Fixes five reported bugs. Same game build as v1.3.1 (Update 2.1, Steam build 26123434). Every player must install the same version.

### Fixed
- **Guest locked out behind code doors:** when the host entered a door code (for example 2605 in Nestor's quest) and walked through, the door closed behind the host and the guest could not open it. Doors and areas that close behind the player now stay open until every player is inside, for every such door in the game. ([issue #29](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/29))
- **Guest dies after disarming the mill grenade trap:** disarming a tripwire grenade in the old mill set the grenade off on the host's side. Disarming now works the same for everyone. ([issue #37](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/37))
- **Partner icon disappears from the compass:** the partner icon no longer vanishes and comes back, near or far. ([issue #22](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/22))
- **Main menu stops responding after toggling co-op:** switching co-op on, off and on again quickly no longer freezes the menu. ([issue #21](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/21))
- **No information when a partner is down:** a downed player sees a countdown, the partner sees "Press F to revive (uses a medkit)", and everyone sees who revived whom. ([issue #20](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/20))

## v1.3.1 (2026-11-01)

Fixes [issue #18](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/18) and lost loot, and makes IP play easier for groups. Same game build as v1.3.0 (Update 2.1, Steam build 26123434). Every player must install the same version.

### Fixed
- **Joiner always hungry and sleepy:** when the joiner's game clock was ahead of the host's, the clock sync set it back, the game counted a whole day passing, and hunger and sleepiness filled up again right after eating or sleeping. The sync no longer moves the clock back. ([issue #18](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/18))
- **Items next to a picked-up item vanished:** picking up one item could hide an identical item lying close to it, for every player. Now only the item you took is removed. Fix by Sternab.

### New
- **IP play with several PCs:** the installer asks for the IP address of every PC that may host, separated by commas. Every player can type the same list, their own address included. Join co-op tries each address until a host answers; Host co-op ignores the list. See `netpeer` in [Flags](FLAGS.md).

### Removed
- The `devdlc` developer switch. NOLA never touches DLC ownership: every player needs their own copy of the game and of every DLC the host uses.

## v1.3.0 (2026-10-31)

This update is about the enemies, mutants and bodies a joiner sees, and about not losing things. It also fixes parts of [issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16). The game build stays Update 2.1 (Steam build 26123434). Every player must install the same version.

### Fixed
#### Your character, saves and items
- **Rejoin keeps money and items:** A joiner who leaves and joins again now keeps their money and items on saves made by game patch 2.1. Before, every 2.1 save fell back to a basic restore that lost them. ([issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16))
- **Items dropped by a joiner:** If the host loads an older save from before it picked up a joiner's drop, the drop comes back on the ground instead of being lost. Taking two stacked drops at once, or holding F to use one from the ground, now gives the right count. ([issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16))

#### Loading and cutscenes
- **Host load freeze:** Loading a save on the host no longer hangs on a stuck loading step. The press-any-button screen after a load now closes by itself in about 30 seconds (it used to wait for a key, and joiners could be let into a frozen world).
- **Esc menu in cutscenes:** Opening the Esc menu during a cutscene no longer freezes the host's game time.

#### Enemies and mutants on a joiner's screen
- **Every nearby enemy is there:** A joiner now sees every enemy and mutant the host has near each player. Before, only the 8 nearest were sent: in a live check 7 of 15 bandits were missing, now none. ([issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16))
- **Enemy health and death:** An enemy's health follows the host, and it dies right after the host's copy dies. Deaths now play the normal death instead of the burn animation. ([issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16))
- **Bloodsuckers:** A bloodsucker that is cloaked for the host is cloaked for the joiner too, and visible when the host sees it. ([issue #16](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/16))
- **Enemy shots:** Joiners now see the bullets of enemies shooting, not only the muzzle flash.
- **Hits:** When a joiner shoots an enemy it flinches and bleeds like it does for the host.
- **Double enemies:** A real enemy and its copy no longer stand in the same place after a reload or a late stream-in.
- **No more rubber band:** Enemies that move on a joiner's screen are no longer pulled back to an old spot by the game.
- **Enemies around a far joiner:** When a joiner is far from the host, for example in a village, the enemies and NPCs around the joiner now appear for the joiner.
- **Leftover props:** Props left behind by a finished NPC action are removed on joiners.

#### Dead bodies
- **Missing corpses:** Bodies that were already lying near a player are now sent to every joiner. Before, some never showed up.
- **Corpses far away:** A body the game removed while a joiner was far away comes back when the joiner returns, in the same place and pose as the host's body.

#### Looks and animation
- **Floating weapons:** The weapon of a hidden NPC no longer floats in the air on a joiner's screen.
- **Enemy looks:** Vests, coats, mutant skins and other look parts now match the host's, and blood and damage marks on a body are copied.
- **Cover:** Enemies in cover keep the cover animation instead of standing up in the middle of it. Not perfect yet, see known issues.
- **Legs:** Walking and running enemies and dogs move their legs in step with the body more often. Fast running can still slide a little.

#### Story and missions
- **Host-only mission objects:** A joiner can no longer touch a mission object that the host's story runs (for example the scanner in the first mission). A short HUD text says why. The object's state (hidden, on, broken) is sent from the host to every joiner.
- **Trigger areas:** A joiner who stands inside a quest trigger area now counts for the host's quest, and the host stays inside while any joiner is in it.

### Also in this build
These changes are in v1.3.0 but were not checked in a live session yet:
- Story quests are run only by the host. Joiners get their effects, dialogs and events from the host.
- Enemy copies on a joiner's screen are neutral to everything, so they no longer fight each other or the local townsfolk.
- A wounded enemy on the host also lies wounded on the joiner, and gets up when the host's one does.
- The bar cutscene in the first story part waits for the host's dialog before the joiner moves on.

## v1.2.1 (2026-10-28)

This update makes NOLA work on the new STALKER 2 game patch (Update 2.1, Steam build 26123434). With v1.2.0 on the new patch the co-op entries were missing from the main menu. Every player must install the same version, and v1.2.1 needs the new game patch.

### Fixed
- **Game patch support:** every game address the mod uses was moved to the new patch, so all co-op features turn on again, including corpse sync and container loot sync.
- **UE4SS start crash ([issue #7](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/7)):** the two UE4SS signature files (`GUObjectArray.lua`, `ProcessLocalScriptFunction.lua`) were updated for the new patch. You no longer need to set `HookProcessLocalScriptFunction = 0`.
- **Quest sync:** the quest sync data was rebuilt from the new patch, so the quest steps the patch changed or added stay in sync between players.

## v1.2.0 (2026-10-25)

This update is about how your friends look and move in your game: the other players' characters now use far more of the game's own animations. It also fixes the problems reported in [issue #6](https://github.com/Joaovitor404silva/NOLA-Stalker2-Coop/issues/6). Every player must install the same version.

### Fixed (issue #6)
- **Movement delay and fast catch-up:** when updates from the other player arrive late, their character keeps moving smoothly instead of freezing and then racing to catch up.
- **Invisible tutorial monster:** the monster after the bunker in the tutorial could hurt and kill a joiner without being visible to them. A joiner now only takes damage from enemies the host also has.
- **Partner gunshots:** you now hear the other player's gunshots and see the muzzle flash and the shot on their character.
- **Connection drops:** a joiner no longer hangs on the loading screen when the host loads. A joiner's game is saved when they leave, and their own worn gear is restored when they join again, so they don't come back holding items they never looted.
- **Death screen:** a co-op death shows the real cause (or the game's default text) instead of always "shot".

### New
- **Friends on the compass:** each other player shows as a marker on your HUD compass at any distance, and it follows them as they move.

### Your partner's character
- **Aiming and lowering the weapon:** rifles and pistols are held up in the aiming pose; pressing H lowers the weapon into the relaxed pose. In a safe zone the weapon is hidden, as it is for you.
- **Shooting:** each shot plays the game's own fire animation for that weapon, on the body and on the gun. The Mosin shows its bolt cycle.
- **Reloads:** rifles, shotguns, the SVD and the PKP play the body and weapon reload together, and the pistol stays in the hand while reloading.
- **Pistol, knife and bolt grips:** proper pistol grip, the game's knife grip (standing, walking, crouched) and a visible bolt in hand. With a detector out, the detector is in the left hand and the bolt in the right.
- **Movement:** lean left and right, crouch and stand-up transitions, smoother blends, vaulting over obstacles instead of through them, and ladder climbing with hands on the rungs.
- **Standing still:** feet stay planted. Before, the legs kept shifting as if the ground height was changing.
- **Stashes and bodies:** a partner who opens a stash crouches and searches for as long as it is open, then stands up when it closes. Searching a body plays the search animation.

### Screenshots
Before and after shots of the partner fixes are in the [v1.2.0 folder](v1.2.0/README.md).

### Known limits
- No crouch-walk animation: the game has none for other characters, so a crouched partner slides along with still legs.
- Throwing the bolt uses the rifle grenade-throw motion.
- Not yet tested in a live session: a grenade throw seen on the partner.
- Movement smoothing over the Steam relay is in this build, but the remaining delay there was not measured (testing used LAN).
- Four and five player sessions are still lightly tested.

## v1.1 (2026-10-21)

### Fixed
- **Ghost enemies:** some enemies (the tutorial bandits, the bandits attacking Zhorik in Zalissya) showed up only for joiners, standing still with no health. They are gone now: joiners see the same enemies as the host.
- **Stash window closing:** after one player emptied a stash (for example the mobile lab stash), the next player's window kept closing. It now opens, empty.
- **Shared stashes and boxes:** items a player puts into a stash or box now show up for everyone. Taking an item removes it for everyone, and only the player who took it gets it.
- **One player per box:** while a player is looking at or using a box, the others can't open it, the same as items on the ground.
- **Items keep everything:** items put into a box or dropped on the ground keep their condition, upgrades, attachments, loaded ammo and ammo type for the other players.
- **Dead bodies:** bodies no longer vanish from a joiner's screen when the host walks far away. They stay while any player is near them.
- **Quest sync:** quests no longer drift apart between host and joiner, and the joiner no longer reloads two or three times in a row to catch up.
- **Zhorik event and story characters:** characters that a quest spawns (Zhorik and his attackers in Zalissya, and others like them) now appear correctly for joiners, so these events play out for everyone.
- **Self-contained install:** every data table the mod needs is now inside the mod itself, so nothing depends on extra files in the bridge folder.

### Known issues (planned for v1.2)
- Joiners see NPC animations reset now and then.
- On a joiner's screen, enemies that die sometimes play the anomaly death animation instead of the right one.
- The compass shows no direction marker for nearby enemies.
- Some enemy animations on a joiner's screen stutter or skip a frame.

## v1.0 (2026-10-21)
First release.

---

[← Back to the overview](README.md)
